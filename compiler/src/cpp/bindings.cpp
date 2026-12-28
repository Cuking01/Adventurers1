#include "bindings.hpp"
#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {

std::optional<Word> tupleSize(Unit& unit, Ty type, const Token& at, const Function* active, Ty context) {
    auto primary = unit.classTemplates.find("std::tuple_size");
    if (primary == unit.classTemplates.end() || unit.record(type).primary == "std::pair") return {};
    auto size = Parser::instantiate(unit, primary->second, {{type}}).type;
    auto member = at;
    member.text = "value";
    auto key = Parser::memberKey(unit, size, member);
    if (auto it = unit.staticMembers.find(key); it != unit.staticMembers.end()) {
        if (!unit.accessible(it->second.owner, it->second.access, active, context))
            fail(at, "inaccessible tuple_size::value");
    } else if (!unit.constants.contains(key))
        return {};
    auto value = unit.constants.find(key);
    if (value == unit.constants.end() || !value->second.type->integral())
        fail(at, "expected an integral constant tuple_size::value");
    return value->second.bits;
}

Ty tupleElement(Unit& unit, Ty type, Index i, const Token& at, const Function* active, Ty context) {
    auto primary = unit.classTemplates.find("std::tuple_element");
    if (primary == unit.classTemplates.end()) fail(at, "missing std::tuple_element");
    auto element = Parser::instantiate(unit, primary->second, {{unit.types.natural, i}, {type}}).type;
    auto member = at;
    member.text = "type";
    auto key = Parser::memberKey(unit, element, member);
    auto alias = unit.aliases.find(key);
    if (alias == unit.aliases.end()) fail(at, "missing tuple_element::type");
    if (auto it = unit.typeMembers.find(key);
        it != unit.typeMembers.end() &&
        !unit.accessible(it->second.owner, it->second.access, active, context))
        fail(at, "inaccessible tuple_element::type");
    if (alias->second == unit.types.unit) fail(at, "void tuple element");
    return alias->second;
}

// Only a member template with a non-type first parameter suppresses ADL.
bool hasIndexedGet(Unit& unit, Ty owner) {
    if (auto it = unit.functionTemplates.find(owner->name + "::get"); it != unit.functionTemplates.end()) {
        for (auto& pattern : it->second)
            if (!pattern.parameters.empty() && pattern.parameters.front().valueType) return true;
    }
    auto& imports = unit.record(owner).usingMethods;
    if (auto it = imports.find("get"); it != imports.end())
        for (auto from : it->second)
            if (hasIndexedGet(unit, from.type)) return true;
    return false;
}
} // namespace

std::vector<BindingAccessor> tupleAccessors(Unit& unit, Ty type, bool lvalue, const Variable& var,
                                            const Function* active, Ty context) {
    auto count = tupleSize(unit, type, var.name, active, context);
    if (!count) return {};
    if (*count != var.bindings.size()) fail(var.name, "tuple binding count mismatch");
    auto path = unit.memberPath(type, "get", true, active, context);
    if (path && path->offset == none) fail(var.name, "ambiguous tuple member get");
    if (path && !hasIndexedGet(unit, path->type)) path.reset();
    if (path && !unit.accessibleBase(type, *path, active, context)) fail(var.name, "inaccessible base class");
    auto names = path ? LookupSet{} : unit.associated("get", {type});
    std::vector<BindingAccessor> accessors;
    for (Index i = 0; i < *count; ++i) {
        auto element = tupleElement(unit, type, i, var.bindings[i], active, context);
        auto get = var.bindings[i];
        get.text = "get";
        std::vector<TemplateArgument> index{{unit.types.natural, i}};
        if (path) {
            auto owner = unit.types.qualified(path->type, readOnly(type));
            auto [fn, base] = chooseImported(unit, {owner, lvalue}, get, {}, &index);
            if (!unit.accessible(owner, base.access, active, context))
                fail(get, "inaccessible tuple member get");
            accessors.push_back({element, fn, path->offset + base.offset, true});
        } else {
            std::vector<ArgumentType> args{{type, lvalue}};
            std::vector<Function*> candidates;
            for (auto& [key, visible] : names) {
                auto name = get;
                name.text = key;
                auto group = Parser::specialize(unit, name, index, args, visible);
                candidates.insert(candidates.end(), group.begin(), group.end());
            }
            if (candidates.empty()) fail(get, "no matching get for tuple binding");
            auto& fn = chooseOverload(unit, get, candidates, args);
            accessors.push_back({element, &fn, 0, false});
        }
    }
    return accessors;
}

RangeAccess rangeAccess(Unit& unit, Ty type, const Token& at, const Function* active, Ty context) {
    if (type->tag == Tag::Array) return {};
    if (type->tag != Tag::Record) fail(at, "expected an array or iterable class");
    enum class Found { absent, value, other };
    auto member = [&](const std::string& name) {
        if (unit.memberPath(type, name, true, active, context) ||
            unit.memberPath(type, name, false, active, context))
            return Found::value;
        if (unit.typeMembers.contains(type->name + "::" + name) ||
            unit.constants.contains(type->name + "::" + name))
            return Found::other;
        return Found::absent;
    };
    auto first = member("begin"), last = member("end");
    if (first != Found::absent && last != Found::absent) {
        if (first != Found::value || last != Found::value) fail(at, "range member is not callable");
        return {true, {}, {}};
    }
    // Provide a complete lookup set, including the global namespace only
    // when it is actually associated. Never add ordinary unqualified names.
    RangeAccess access;
    access.begin.ordinary = unit.associated("begin", {type});
    access.end.ordinary = unit.associated("end", {type});
    if (access.begin.ordinary.empty() || access.end.ordinary.empty())
        fail(at, "range requires a begin/end pair");
    return access;
}
} // namespace advcc::cpp
