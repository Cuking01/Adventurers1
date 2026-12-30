#include "template_object.hpp"
#include "generator.hpp"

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
    bool local = false;
    bool nominal = false;
    void arguments(std::span<const TemplateArgument> args) {
        key += "<";
        for (const auto& arg : args) {
            if (arg.primary)
                key += "template(" + arg.primary->name.text + ")";
            else
                append(arg.type);
            if (arg.value && arg.type->tag == Tag::Record) {
                const auto& name = unit.globals.at(*arg.value).name.text;
                key += "={";
                for (Word cell : unit.constantObjects.at(name).cells)
                    key += std::to_string(cell) + ",";
                key += "}";
            } else if (arg.value && *arg.value && arg.type->codePointer()) {
                const auto& fn = unit.symbolicFunction(*arg.value, site);
                local |= (fn.flags.internal && !fn.owner) || fn.templateInstance;
                key += "=function:" + fn.name.text;
                append(fn.type);
            } else if (arg.value)
                key += "=" + std::to_string(*arg.value);
            key += ",";
        }
        key += ">";
    }

    void access(Access level) {
        key += level == Access::public_ ? '+' : level == Access::protected_ ? '#' : '-';
    }

    std::string enumName(Ty type) {
        const auto& name = type->name;
        if (!name.contains('$')) return name;
        if (name.contains("$anonymous") || name.starts_with("$enum") || name.contains("::$enum")) {
            local = true;
            return name;
        }
        // An enclosing class template's parser serial depends on the order
        // in which specializations were requested in this translation unit.
        for (auto sep = name.find("::", name.find('$')); sep != std::string::npos;
             sep = name.find("::", sep + 2)) {
            auto owner = unit.records.find(name.substr(0, sep));
            if (owner == unit.records.end() || owner->second.primary.empty()) continue;
            InterfaceType identity(unit, site);
            auto prefix = identity.descriptor(owner->second.type);
            local |= identity.internal();
            return prefix + name.substr(sep);
        }
        return name;
    }

    void enumeration(Ty type) {
        type = unit.types.plain(type);
        if (nominal) {
            key += "enum{" + enumName(type) + "}";
            return;
        }
        const auto [it, first] = enums.emplace(type, enums.size());
        key += "enum#" + std::to_string(it->second);
        if (!first) return;
        // A declaration and a definition have the same layout and overload
        // key. Compare the enumerators separately for the selected objects.
        key += "{" + enumName(type);
        if (type->count) key += '!';
        if (unit.fixedEnums.contains(type)) key += ':';
        append(type->sub);
        key += '}';
    }

    void record(Ty type) {
        const auto& r = unit.declaration(type);
        local |= r.lambda != nullptr || type->name.contains("$anonymous");
        if (nominal) {
            key += "record{" + (r.primary.empty() ? type->name : r.primary);
            arguments(r.arguments);
            key += "}";
            return;
        }
        const auto [it, first] = records.emplace(r.type, records.size());
        key += "#" + std::to_string(it->second);
        if (!first) return;
        if (r.union_) key += "union";
        if (r.polymorphic) key += "virtual";
        key += "{" + (r.primary.empty() ? type->name : r.primary);
        arguments(r.arguments);
        key += ":" + std::to_string(r.size);
        // Non-virtual bases have fixed offsets, including repeated bases
        // via distinct paths. Member pointer receivers rely on this layout.
        for (const auto& base : r.bases) {
            key += "^" + std::to_string(base.offset);
            access(base.access);
            append(base.type);
        }
        for (auto [before, width] : r.bitPadding)
            key += "~" + std::to_string(before) + ":" + std::to_string(width);
        for (auto& field : r.fields) {
            key += ";" + field.var.name.text + "@" + std::to_string(field.offset);
            if (field.var.bits)
                key +=
                    ":" + std::to_string(field.var.bits.shift) + "/" + std::to_string(field.var.bits.width);
            access(field.var.flags.access);
            if (field.var.flags.mutable_) key += "m";
            if (field.var.flags.attributes && field.var.flags.attributes->noUniqueAddress) key += "n";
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
            // An opaque handle can point to a forward-declared record.
            // Its ABI depends on the nominal type, not the visible fields.
            if (!nominal && type->sub->tag == Tag::Record) {
                const auto& r = unit.declaration(type->sub);
                local |= r.lambda != nullptr || type->sub->name.contains("$anonymous");
                key += type->sub->readOnly ? "const{" : "{";
                key += r.primary.empty() ? type->sub->name : r.primary;
                arguments(r.arguments);
                key += "}";
            } else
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
            local = true;
            break;
        default:
            key += describe(type);
        }
        key += ")";
    }

  public:
    InterfaceType(Unit& unit, const Token& site) : unit(unit), site(site) {}
    TypeContract enumContract(Ty type) {
        TypeContract contract{"enum " + enumName(type), signature(type), {}};
        if (auto it = unit.enumerators.find(type->name); it != unit.enumerators.end()) {
            // Preserve order, aliases and evaluated values, including {}.
            contract.definition = "{";
            for (const auto& item : it->second) {
                auto bits = unit.constants.at(type->name + "::" + item).bits;
                contract.definition += item + "=" + std::to_string(bits) + ";";
            }
            contract.definition += "}";
        }
        return contract;
    }
    std::string descriptor(Ty type) {
        key = "$typeinfo/";
        nominal = true;
        return signature(type);
    }
    std::string signature(Ty type) {
        append(type);
        return std::move(key);
    }
    std::string overload(Ty fn) {
        key = "(";
        for (auto p : fn->parameters)
            append(unit.types.plain(p));
        return key + ")";
    }
    std::string specialization(const Pattern& pattern, const Instance& item) {
        key = pattern.name.text;
        arguments(item.arguments);
        // Defaults determined solely by the pack already have a stable
        // spelling. A deduced tail can vary independently of that pack.
        if (std::ranges::any_of(pattern.afterPack, [&](const auto& p) { return pattern.mentions(p); }))
            arguments(item.afterPack);
        return std::move(key);
    }
    bool internal() const { return local; }
};

// Parser names for specializations contain local serial numbers. Rebuild
// their identities from template arguments, including non-type arguments.
std::string externalName(Unit& unit, const Token& token, const Pattern* pattern = nullptr) {
    std::string name = token.text;
    if (pattern) {
        for (const auto& item : pattern->instances) {
            if (item.name != name) continue;
            InterfaceType key(unit, token);
            name = key.specialization(*pattern, item);
            if (key.internal()) return {};
            break;
        }
    }
    if (const auto sep = memberSeparator(name); sep != std::string::npos) {
        auto owner = unit.records.find(name.substr(0, sep));
        if (owner != unit.records.end() && !owner->second.primary.empty()) {
            InterfaceType key(unit, token);
            name = key.signature(owner->second.type) + name.substr(sep);
            if (key.internal()) return {};
        }
    }
    return name;
}

bool privateName(const std::string& name) {
    return name.empty() || name.contains("$anonymous") || name.contains("$lambda") ||
           name.contains("$inherited") || name.starts_with("$");
}
} // namespace

// Names carry the nominal class and every canonical word, in declaration
// layout order. No source spelling, address, hash or allocation order can
// distinguish equal parameter objects in different translation units.
std::string structuralName(Unit& unit, const ConstantObject& image, const Token& at) {
    InterfaceType identity(unit, at);
    auto type = identity.descriptor(unit.types.plain(image.type));
    std::string key = identity.internal() ? "$object$" : "__adv$object$";
    const char digits[] = "0123456789abcdef";
    for (unsigned char c : type) {
        key += digits[c >> 4];
        key += digits[c & 15];
    }
    for (Word cell : image.cells) key += "$" + std::to_string(cell);
    return key;
}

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
        if (value.kind == Kind::global) (value.pastEnd ? tx.pastEndCells : tx.dataCells).push_back(slot);
    }
    code.resize(first);
}

bool Translation::sharedData(const Variable& v) const {
    if (v.flags.inlined) return true;
    if (auto it = unit.staticMembers.find(v.name.text); it != unit.staticMembers.end())
        return v.flags.constant || unit.declaration(it->second.owner).templatedBody();
    return v.name.text.contains('$') && !privateName(v.name.text);
}

void Translation::finishObject(Object& object) {
    for (const auto& [name, type] : unit.aliases) {
        if (type->tag != Tag::Enum || name != type->name) continue;
        const Token site{TokenKind::identifier, name, {}};
        InterfaceType key(unit, site);
        auto contract = key.enumContract(type);
        if (!key.internal()) object.contracts.push_back(std::move(contract));
    }
    std::ranges::sort(object.contracts, {}, &TypeContract::name);
    // Do not serialize the pointer ordering of Unit::typeDescriptors.
    // Incomplete pointees and full definitions must agree on identity.
    std::map<std::string, Index> descriptors;
    for (auto [type, var] : unit.typeDescriptors) {
        auto entry = globals.find(var->name.text);
        if (entry == globals.end() || entry->second.address == none) continue;
        InterfaceType identity(unit, var->name);
        auto key = identity.descriptor(type);
        if (!identity.internal()) descriptors.emplace(std::move(key), entry->second.address);
    }
    for (const auto& [name, address] : descriptors)
        object.symbols.push_back({name, SymbolKind::data, address, 1, "type_info", false, true});
    for (const auto& [name, group] : functions) {
        for (const auto& fn : group) {
            const auto& f = *fn.syntax;
            if (fn.system || fn.id == none) continue;
            if ((f.flags.internal && !f.owner) || privateName(name)) {
                if (!f.emitsBody() && (f.origin || f.templateUse == TemplateUse::externalInstantiation))
                    fail(f.name, "missing definition for a translation-unit-local specialization");
                continue;
            }
            auto identity = externalName(unit, f.name, f.origin);
            if (identity.empty()) {
                if (!f.emitsBody())
                    fail(f.name, "missing definition for a translation-unit-local specialization");
                continue;
            }
            InterfaceType args(unit, f.name), abi(unit, f.name);
            auto overload = args.overload(f.type);
            if (f.method()) overload += "@method";
            if (f.special == Special::conversion)
                overload += InterfaceType(unit, f.name).signature(f.type->sub);
            if (f.refQualifier == RefQualifier::lvalue) overload += "&";
            if (f.refQualifier == RefQualifier::rvalue) overload += "&&";
            if (f.restriction)
                for (const auto& t : f.restriction->spelling)
                    overload += " " + t.text;
            if (args.internal()) {
                if (!f.emitsBody())
                    fail(f.name, "missing definition for a function with a local parameter type");
                continue;
            }
            bool merge = f.flags.inlined || f.flags.constant || f.flags.defaulted || f.inherited ||
                         (f.templateUse != TemplateUse::specialization &&
                          (f.templateInstance || (f.owner && unit.declaration(f.owner).templatedBody())));
            // Inline copies share function-local statics, including the
            // initialization guard. Ordinals distinguish shadowed names.
            if (auto it = localStorage.find(&f); merge && it != localStorage.end()) {
                unsigned ordinal = 0;
                for (auto range : it->second)
                    object.symbols.push_back(
                        {"$static/" + identity + overload + "/" + std::to_string(ordinal++), SymbolKind::data,
                         range.address, range.cells, "local-storage", false, true});
            }
            object.symbols.push_back({std::move(identity), SymbolKind::function, fn.id, 0,
                                      abi.signature(f.type), !f.emitsBody(), merge, std::move(overload)});
        }
    }
    for (const auto& [name, data] : globals) {
        if (data.address == none || privateName(name)) continue;
        const auto& v = *data.syntax;
        const bool member = unit.staticMembers.contains(name);
        const bool shared = sharedData(v);
        if (!member && (v.flags.internal || (readOnly(v.type) && !shared && !data.declaredExtern))) continue;
        auto identity = externalName(unit, v.name);
        if (name.contains('$')) {
            auto family = unit.variableTemplates.find(name.substr(0, name.find('$')));
            if (family != unit.variableTemplates.end())
                identity = externalName(unit, v.name, &family->second);
        }
        if (identity.empty()) continue;
        InterfaceType abi(unit, v.name);
        // The outer extent is checked separately through the storage width.
        const bool array = v.type->tag == Tag::Array;
        const bool unbounded = array && !v.type->count && v.flags.external;
        auto signature = array ? "array:" + abi.signature(v.type->sub) : abi.signature(v.type);
        if (abi.internal() && !v.flags.external && !shared) continue;
        object.symbols.push_back({std::move(identity),
                                  SymbolKind::data,
                                  data.address,
                                  unit.cells(unbounded ? data.type->sub : data.type, v.name.location),
                                  std::move(signature),
                                  v.flags.external,
                                  shared,
                                  {},
                                  unbounded});
    }
    auto& module = result.module;
    if (!module.functions.empty()) {
        module.entry = 0;
        ir::verify(module);
    }
    object.module = std::move(module);
    object.functionCells = std::move(functionCells);
    object.globalCells = std::move(dataCells);
    object.pastEndCells = std::move(pastEndCells);
}
} // namespace advcc::cpp
