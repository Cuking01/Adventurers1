#pragma once

#include "ast.hpp"

namespace advcc::cpp {
// A source comparison returns a bool (0 or 1), whereas VM comparisons
// produce word masks. "invert" also handles floating != with NaNs.
struct Arithmetic {
    Op op;
    Ty lhs;
    Ty rhs;
    Ty result;
    bool swap = false;
    bool invert = false;
};

Ty common(Types& types, Ty a, Ty b);
Arithmetic arithmetic(Types& types, const Token& token, Ty a, Ty b);
Op numericCast(Ty from, Ty to);
std::optional<Literal> intrinsicConstant(Types& types, std::string_view name);
Literal castConstant(Types& types, const Token& token, Literal input, Ty to);
} // namespace advcc::cpp
