#pragma once
#include "ast.hpp"

namespace advcc::cpp {
// A string literal may have its own optional braces when initializing a
// character array. Arrays of pointers or records consume one literal per item.
E characterInitializer(Ty element, E init);
std::size_t arrayElements(Ty element, E init);
Ty arrayBound(Types& t, const Variable& var, Ty type = nullptr);

// A missing pair of braces needs one temporary list for the current
// subarray. Its address is valid until the next call to take(). In
// particular, repeated constant evaluation does not grow the unit's AST.
struct ArrayCursor {
    E init;
    std::size_t next{};
    Expr group{Form::list, {}};
    E take(Ty element);
};
} // namespace advcc::cpp
