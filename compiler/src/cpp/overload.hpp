#pragma once

#include "ast.hpp"

#include <span>

namespace advcc::cpp {

// The constant evaluator and the IR generator should select the same
// declaration before either one evaluates the body.
struct ArgumentType {
    Ty type;
    bool lvalue{};
    bool nullConstant{};
};

// Candidates for one implicit conversion. Each constructor argument must
// bind by a standard conversion, without invoking another user conversion.
std::vector<Function*> conversionConstructors(Unit& unit, ArgumentType arg, Ty target);
Function& chooseOverload(Unit& unit, const Token& name, std::span<Function* const> candidates,
                         std::span<const ArgumentType> args);
E defaultArgument(const Unit& unit, const Function& fn, std::size_t index);

} // namespace advcc::cpp
