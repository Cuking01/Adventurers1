#pragma once

#include "ast.hpp"

namespace advcc::cpp {

// A structural argument is represented by an ordinary immutable global.
// Only evaluated uses materialize storage in the VM. A local declaration
// index is sufficient for deduction and is never part of a link symbol.
void checkStructuralType(Unit& unit, Ty type, const Token& at);
std::string structuralName(Unit& unit, const ConstantObject& image, const Token& at);
Literal templateOperand(Unit& unit, E expr, Ty context, Ty expected, bool substituting);

} // namespace advcc::cpp
