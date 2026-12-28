#include "generator.hpp"
#include "overload.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {

// The IR alone cannot distinguish an int from a bool, a reference from
// a pointer, or two unrelated records. Encode the public type graph in
// traversal order, without any translation-unit-specific type IDs.
class InterfaceType {
    Unit& unit;
    const Token& site;
    std::map<Ty, std::size_t> records;
    std::map<Ty, std::size_t> enums;
    std::string key = "cpp2:";
    std::vector<std::string> typeFunctions;

    void access(Access level) {
        key += level == Access::public_ ? '+' : level == Access::protected_ ? '#' : '-';
    }

    void enumeration(Ty type) {
        type = unit.types.plain(type);
        if (type->name.starts_with("$enum") || type->name.contains("::$enum"))
            fail(site, "module interface requires a named, non-local enumeration");
        const auto [it, first] = enums.emplace(type, enums.size());
        key += "enum#" + std::to_string(it->second);
        if (!first) return;
        key += "{" + type->name;
        if (type->count) key += '!';
        if (unit.fixedEnums.contains(type)) key += ':';
        append(type->sub);
        // The same word must denote the same action in every instance.
        // Compare evaluated values, independent of how they were spelled.
        for (const auto& item : unit.enumerators.at(type->name)) {
            auto bits = unit.constants.at(type->name + "::" + item).bits;
            key += ";" + item + "=" + std::to_string(bits);
        }
        key += '}';
    }

    void argumentValue(Ty type, Word value) {
        if (value && type->memberPointer() && !type->memberFunction() &&
            unit.record(unit.memberClass(type)).union_)
            fail(site, "module template argument cannot identify overlapping union members");
        if (!value || !type->codePointer()) {
            key += "=" + std::to_string(value);
            return;
        }
        // The constant evaluator numbers declarations within one translation
        // unit. Resolve the symbol when the owning instance is known.
        const auto& fn = unit.symbolicFunction(value, site);
        if (fn.owner || fn.flags.internal || fn.templateInstance || fn.origin)
            fail(site, "function pointer template argument in module interface requires a public "
                       "non-template free function");
        key += "=function";
        typeFunctions.push_back(fn.name.text);
    }

    void record(Ty type) {
        const auto& r = unit.record(type);
        if (!r.size || r.lambda || r.enclosing || r.polymorphic || r.destructor)
            fail(site, "module interface requires a complete, non-polymorphic data record");
        const auto [it, first] = records.emplace(r.type, records.size());
        key += "#" + std::to_string(it->second);
        if (!first) return; // e.g. a pointer to the enclosing record
        // Ordinary constructors build the object on one side of a call.
        // Views can cross by value without transferring any ownership.
        // Keep user-declared copy/move construction out of the contract.
        if (r.constructors) {
            if (r.union_ || r.inactive.copyConstructor || r.inactive.move ||
                std::ranges::any_of(r.methods, [&](auto fn) {
                    return fn->special == Special::constructor && transferParameter(unit, *fn);
                }))
                fail(site, "module interface requires a data record with implicit copy/move construction");
            key += "ctor";
        }
        if (r.union_) key += "union";
        key += "{" + (r.primary.empty() ? type->name : r.primary) + "<";
        for (const auto& arg : r.arguments) {
            if (arg.primary) {
                if (arg.primary->owner) fail(site, "module interface cannot name a nested template argument");
                key += "template(" + arg.primary->name.text + ")";
            } else
                append(arg.type);
            if (arg.value) argumentValue(arg.type, *arg.value);
            key += ",";
        }
        key += ">:" + std::to_string(r.size);
        // Non-virtual bases have fixed offsets, including repeated bases
        // via distinct paths. Member pointer receivers rely on this layout.
        for (const auto& base : r.bases) {
            key += "^" + std::to_string(base.offset);
            access(base.access);
            append(base.type);
        }
        for (auto& field : r.fields) {
            key += ";" + field.var.name.text + "@" + std::to_string(field.offset);
            access(field.var.flags.access);
            if (field.var.flags.mutable_) key += "m";
            append(field.var.type);
        }
        key += "}";
    }

    void append(Ty type) {
        key += type->readOnly ? "c(" : "(";
        switch (type->tag) {
        case Tag::Array:
            key += "[" + std::to_string(type->count) + "]";
            append(type->sub);
            break;
        case Tag::MemberPointer:
            key += "member";
            record(unit.memberClass(type));
            append(type->sub);
            break;
        case Tag::Reference:
        case Tag::RReference:
        case Tag::Pointer:
            key += type->tag == Tag::Pointer ? "*" : type->tag == Tag::Reference ? "&" : "&&";
            append(type->sub);
            break;
        case Tag::Function:
            key += type->constMethod ? "fn:const" : "fn";
            if (type->refQualifier == RefQualifier::lvalue) key += "&";
            if (type->refQualifier == RefQualifier::rvalue) key += "&&";
            append(type->sub);
            for (auto p : type->parameters)
                append(p);
            break;
        case Tag::Record:
            record(type);
            break;
        case Tag::Enum:
            enumeration(type);
            break;
        case Tag::Auto:
        case Tag::Query:
            fail(site, "unresolved module interface type");
        default:
            key += describe(type);
        }
        key += ")";
    }

  public:
    InterfaceType(Unit& unit, const Token& site) : unit(unit), site(site) {}
    void assign(Symbol& symbol, Ty type) {
        append(type);
        symbol.type = std::move(key);
        symbol.typeFunctions = std::move(typeFunctions);
    }
};

Symbol dataSymbol(Unit& unit, const Global& data, bool imported) {
    auto& name = data.syntax->name;
    Symbol result{name.text, SymbolKind::data, data.address, unit.cells(data.type, name.location),
                  {},        imported};
    InterfaceType(unit, name).assign(result, data.type);
    return result;
}

Symbol functionSymbol(Unit& unit, const Callable& fn, bool imported) {
    auto& syntax = *fn.syntax;
    Symbol result{syntax.name.text, SymbolKind::function, fn.id, 0, {}, imported};
    InterfaceType(unit, syntax.name).assign(result, syntax.type);
    return result;
}
} // namespace

// Work on exactly one already type-checked, straight-line initializer.
// A call, a read of other storage or a write outside the declaration must
// keep the whole initializer dynamic, including its final address stores.
void Generator::staticAddresses(const Variable& var, std::size_t first) {
    auto& code = f.blocks[block].code;
    if (first >= code.size()) return;
    auto type = var.type;
    while (type->tag == Tag::Array)
        type = type->sub;
    if (type->tag == Tag::Record) {
        const auto& r = unit.record(type);
        if (r.lambda || r.constructors || r.destructor || !r.bases.empty() || !r.virtuals.empty()) return;
        for (const auto& field : r.fields)
            if (field.var.type->object()) return;
    } else if (!type->pointer() && !type->reference() && !type->memberFunction()) {
        return;
    }

    using ir::Kind;
    struct Cell {
        Kind kind;
        Word bits;
        Index remaining = 0; // cells remaining in the original named object
        bool pastEnd{};
    };
    const auto dest = tx.globals.at(var.name.text).address;
    const auto width = unit.cells(var.type, var.name.location);
    std::vector<Cell> values, writes;
    const auto start = code[first];
    for (Id id : std::span(code).subspan(first)) {
        // All inputs must originate in this same slice. Reject gaps from
        // control-flow expansion or an out-of-line instruction sequence.
        if (id != start + values.size()) return;
        const auto& node = f.nodes[id];
        for (Id input : node.inputs)
            if (input < start || input >= id) return;
        Cell value{node.kind, node.data};
        if (node.kind == Kind::function) {
            ++value.bits; // the stored pointer is one-based
        } else if (node.kind == Kind::global) {
            const auto& ranges = tx.globalRanges;
            auto it = std::ranges::lower_bound(ranges, node.data, {}, &std::pair<Index, Index>::first);
            if (it != ranges.end() && it->first == node.data) value.remaining = it->second;
        } else if (node.kind == Kind::constant) {
            if (node.type == ir::Type::pointer && node.data) return;
        } else if (node.kind == Kind::store || node.kind == Kind::compute) {
            if (node.inputs.size() != 2) return;
            const auto& a = values[node.inputs[0] - start];
            const auto& b = values[node.inputs[1] - start];
            if (node.kind == Kind::store) {
                if (a.kind != Kind::global || a.bits != dest + writes.size() || writes.size() == width)
                    return;
                writes.push_back(b);
            } else if (node.op == Op::MUL && a.kind == Kind::constant && b.kind == Kind::constant &&
                       a.bits < none && b.bits < none) {
                // Array indexing can multiply a literal by the element width.
                value = {Kind::constant, a.bits * b.bits};
            } else if (node.op == Op::ADD && node.type == ir::Type::pointer && a.kind == Kind::function &&
                       b.kind == Kind::constant && !functionNumber(b.bits)) {
                // Receiver adjustments do not change the function number.
                value = {Kind::function, a.bits + b.bits};
            } else if (node.op == Op::ADD && a.kind == Kind::global && b.kind == Kind::constant &&
                       a.remaining && b.bits <= a.remaining) {
                // The one-past value relocates via the last cell of its
                // original object, even if another import follows it.
                value = {Kind::global, a.bits + b.bits, a.remaining - Index(b.bits), b.bits == a.remaining};
            } else {
                return;
            }
        } else {
            return;
        }
        values.push_back(value);
    }
    if (writes.size() != width) return;
    for (Index i = 0; i < width; ++i) {
        const auto slot = dest - 1 + i;
        const auto& value = writes[i];
        module().globals[slot] = value.bits;
        if (value.kind == Kind::function) tx.functionCells.push_back(slot);
        if (unit.objectMode && value.kind == Kind::global)
            (value.pastEnd ? tx.pastEndCells : tx.dataCells).push_back(slot);
    }
    code.resize(first);
}

void Translation::prepareImports(Object& object) {
    // Merge forward declarations first: an extern prototype followed by
    // a local definition is a definition, not a request for a binding.
    for (auto& [name, group] : functions) {
        for (auto& fn : group) {
            const auto& syntax = *fn.syntax;
            if (fn.system || syntax.body || !syntax.flags.external) continue;
            if (syntax.owner || syntax.flags.deleted || syntax.flags.constant || group.size() != 1 ||
                name == "init")
                fail(syntax.name, "expected a unique external function declaration");
            schedule(fn);
            object.symbols.push_back(functionSymbol(unit, fn, true));
        }
    }
    for (auto& [name, var] : globals) {
        if (!var.syntax->flags.external) continue;
        if (var.type->tag == Tag::Array && !var.type->count)
            fail(var.syntax->name, "external data import requires an array bound");
        storage(var);
        object.symbols.push_back(dataSymbol(unit, var, true));
    }
}

void Translation::finishObject(Object& object, std::span<const std::string> exports) {
    std::set<std::string> seen;
    for (const auto& name : exports) {
        if (!seen.insert(name).second) throw Error({"<export>"}, "duplicate export '" + name + "'");
        if (auto it = globals.find(name); it != globals.end()) {
            auto& data = it->second;
            auto& v = *data.syntax;
            if (v.flags.internal || v.flags.external || unit.staticMembers.contains(name))
                fail(v.name, "expected a public data definition for export");
            storage(data); // a constexpr object may have no other runtime use
            object.symbols.push_back(dataSymbol(unit, data, false));
        } else if (auto it = functions.find(name); it != functions.end()) {
            auto& fn = it->second.front();
            auto& f = *fn.syntax;
            if (it->second.size() != 1 || f.owner || f.flags.internal || !f.body || fn.system ||
                f.flags.immediate || fn.id == none)
                fail(f.name, "expected a unique public function definition for export");
            object.symbols.push_back(functionSymbol(unit, fn, false));
        } else
            throw Error({"<export>"}, "unknown export '" + name + "'");
    }
    auto& module = result.module;
    if (!module.functions.empty()) {
        module.entry = 0;
        ir::verify(module);
    }
    object.module = std::move(module);
    object.initializer = result.initializer;
    object.functionCells = std::move(functionCells);
    object.globalCells = std::move(dataCells);
    object.pastEndCells = std::move(pastEndCells);
}
} // namespace advcc::cpp
