#pragma once

#include "ast.hpp"

namespace advcc::cpp {

// Starting a variant's lifetime by assignment cannot run a constructor.
// The union's own default initialization may instead select a field with
// an initializer, even if other alternatives need explicit construction.
bool implicitUnionLifetime(Unit& unit, Ty type, Ty context);
bool defaultUnionAvailable(Unit& unit, const Record& rec);
bool trivialUnionDestructor(Unit& unit, const Record& rec);
bool trivialUnionTransfer(Unit& unit, const Record& rec, bool assignment, Ty parameter,
                          const Function* active, const Token& at);

} // namespace advcc::cpp
