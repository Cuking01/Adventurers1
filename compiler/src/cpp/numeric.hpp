#pragma once

#include "ast.hpp"

#include <utility>

namespace advcc::cpp {
// Validate a number without imposing a machine range on its spelling.
bool floatingSpelling(Types& types, const Token& token);

// Shared by emitted code and unevaluated operands (e.g. iterator probes).
bool hasPointerStride(Unit& unit, Ty pointer);
const char* incrementError(Unit& unit, Ty type, bool lvalue);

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

// __adv_bit_cast(To{}, value) uses an empty construction as a type tag.
// Neither path evaluates the tag or performs a numeric conversion.
template <class Read> auto bitCastOperand(Types& types, E call, Read read) {
    const auto& at = call->args.front()->token;
    if (call->args.size() != 3 || call->args[1]->form != Form::construct || !call->args[1]->args.empty())
        fail(at, "expected __adv_bit_cast(To{}, value)");
    auto check = [&](Ty type) {
        if (!type || (type->tag != Tag::Int && type->tag != Tag::UInt && type->tag != Tag::Double))
            fail(at, "bit_cast requires a 64-bit integer or double");
    };
    auto target = call->args[1]->type;
    check(target);
    auto value = read(call->args[2]);
    check(value.type);
    return std::pair{types.plain(target), value};
}

Ty common(Types& types, Ty a, Ty b);
// Operand conversions still check null constants and access to the chosen base.
Ty commonPointer(Unit& unit, Ty a, Ty b, const Token& at);
Arithmetic arithmetic(Types& types, const Token& token, Ty a, Ty b);
Op numericCast(Ty from, Ty to);
// The destination is known only after overload resolution or aggregate layout.
// Supply an already evaluated value when inside constant evaluation.
void checkListConversion(Unit& unit, E init, Ty from, Ty to, std::optional<Word> known = {},
                         Ty context = nullptr, const Function* active = nullptr, bool substituting = false);
std::optional<Literal> intrinsicConstant(Types& types, std::string_view name);
Literal castConstant(Types& types, const Token& token, Literal input, Ty to);
} // namespace advcc::cpp
