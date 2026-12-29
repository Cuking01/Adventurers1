#pragma once

#include "ast.hpp"

namespace advcc::cpp {

// Parameter declarations use the explicit flag for the leading 'this'.
// Their functions use the ordinary call ABI and have no hidden pointer.
inline bool explicitObject(const Function& function) {
    const auto index = std::size_t(function.method());
    return function.owner && function.parameters.size() > index && function.parameters[index].flags.explicit_;
}

inline bool explicitObjectLambda(const Lambda& lambda) {
    return lambda.generic && lambda.generic->tokens.size() > 1 && lambda.generic->tokens[1].text == "this";
}

// Deduction of a member template needs the receiver before there is a
// specialization. Look at the original declarator, without instantiating it.
inline bool explicitObjectGroup(Unit& unit, Ty owner, const Token& name) {
    const auto& record = unit.record(owner);
    auto key = name.text.contains("::") ? name.text : record.type->name + "::" + name.text;
    bool hasExplicit = false, other = false;
    auto note = [&](bool explicitReceiver) {
        hasExplicit |= explicitReceiver;
        other |= !explicitReceiver;
    };
    for (const auto* fn : record.methods)
        if (fn->name.text == key) note(explicitObject(*fn));
    if (auto group = unit.functionTemplates.find(key); group != unit.functionTemplates.end())
        for (const auto& pattern : group->second) {
            auto first = pattern.head.open + 1;
            note(first < pattern.tokens.size() && pattern.tokens[first].text == "this");
        }
    if (hasExplicit && other) fail(name, "mixed explicit and implicit object overloads are unsupported");
    return hasExplicit;
}

} // namespace advcc::cpp
