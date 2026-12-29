#pragma once
#include "ast.hpp"

#include <functional>

namespace advcc::cpp {
// A string literal may have its own optional braces when initializing a
// character array. Arrays of pointers or records consume one literal per item.
E characterInitializer(Ty element, E init);

// When the next element is an aggregate class, a clause that already
// converts to the whole object prevents brace elision. Probe the clause's
// type without executing it or evaluating an in-class initializer.
using InitProbe = std::function<ArgumentType(E)>;
ArgumentType initializerType(Unit& unit, E item);
bool callbackInitializer(const Unit& unit, E item);
std::size_t arrayElements(Unit& unit, Ty element, E init, const InitProbe& probe = {});
Ty arrayBound(Unit& unit, const Variable& var, Ty type = nullptr, const InitProbe& probe = {});

// A missing pair of braces needs one temporary list for the current
// subobject. Its address is valid until the next call to take(). In
// particular, repeated constant evaluation does not grow the unit's AST.
struct ArrayCursor {
    Unit& unit;
    E init;
    std::size_t next{};
    Expr group{Form::list, {}};
    E take(Ty element, const InitProbe& probe = {});
};
} // namespace advcc::cpp
