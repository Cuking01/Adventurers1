#include "generator.hpp"

namespace advcc::cpp {
namespace {

// The IR alone cannot distinguish an int from a bool, a reference from
// a pointer, or two unrelated records. Encode the public type graph in
// traversal order, without any translation-unit-specific type IDs.
class InterfaceType {
    Unit& unit;
    const Token& site;
    std::map<Ty, std::size_t> records;
    std::string key = "cpp1:";

    void record(Ty type) {
        const auto& r = unit.record(type);
        if (!r.size || r.lambda || r.enclosing || !r.bases.empty() || !r.virtuals.empty() || r.constructors ||
            r.destructor)
            fail(site, "module interface requires a complete, non-polymorphic data record");
        const auto [it, first] = records.emplace(r.type, records.size());
        key += "#" + std::to_string(it->second);
        if (!first) return; // e.g. a pointer to the enclosing record
        key += "{" + (r.primary.empty() ? type->name : r.primary) + "<";
        for (const auto& arg : r.arguments) {
            append(arg.type);
            if (arg.value) key += "=" + std::to_string(*arg.value);
            key += ",";
        }
        key += ">:" + std::to_string(r.size);
        for (auto& field : r.fields) {
            key += ";" + field.var.name.text + "@" + std::to_string(field.offset);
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
        case Tag::Reference:
        case Tag::RReference:
        case Tag::Pointer:
            key += type->tag == Tag::Pointer ? "*" : type->tag == Tag::Reference ? "&" : "&&";
            append(type->sub);
            break;
        case Tag::Function:
            key += "fn";
            append(type->sub);
            for (auto p : type->parameters)
                append(p);
            break;
        case Tag::Record:
            record(type);
            break;
        case Tag::Enum:
            key += "enum " + type->name + (type->count ? "!" : "");
            append(type->sub);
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
    std::string operator()(Ty type) {
        append(type);
        return std::move(key);
    }
};

Symbol dataSymbol(Unit& unit, const Global& data, bool imported) {
    auto& name = data.syntax->name;
    return {name.text,
            SymbolKind::data,
            data.address,
            unit.cells(data.type, name.location),
            InterfaceType(unit, name)(data.type),
            imported};
}

Symbol functionSymbol(Unit& unit, const Callable& fn, bool imported) {
    auto& syntax = *fn.syntax;
    return {syntax.name.text, SymbolKind::function, fn.id, 0, InterfaceType(unit, syntax.name)(syntax.type),
            imported};
}
} // namespace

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
    for (auto& [name, var] : globals)
        if (var.syntax->flags.external) object.symbols.push_back(dataSymbol(unit, var, true));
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
}
} // namespace advcc::cpp
