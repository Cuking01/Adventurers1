#pragma once

#include "overload.hpp"

#include <array>

namespace advcc::cpp {

inline bool orderingOperator(std::string_view op) {
    return op == "<" || op == ">" || op == "<=" || op == ">=" || op == "<=>";
}

inline bool comparisonOperator(std::string_view op) {
    if (op.starts_with("operator")) op.remove_prefix(8);
    return orderingOperator(op) || op == "==" || op == "!=";
}

// Resolve all viable overloads before invoking any of them. The receiver
// and parameter ranks of a reversed candidate refer to the original source
// operands. Only the winner's arguments will be converted and evaluated.
enum class Rewrite { none, forward, reversed };

struct ComparisonGroup {
    std::optional<Base> owner;
    std::vector<Function*> functions;
};

struct ComparisonChoice {
    Token name;
    MemberChoice target;
    Base owner;
    Rewrite rewrite;
};

int orderReversedPatterns(Unit& unit, Ty firstOwner, const Function& first, Ty secondOwner,
                          const Function& second);

std::optional<ComparisonChoice>
chooseComparison(Unit& unit, E expr, std::array<ArgumentType, 2> operands,
                 const std::function<ComparisonGroup(const Token&, bool)>& lookup,
                 const std::function<void()>& synchronize = {}, bool substituting = false);

template <class Value, class Negate, class CompareZero>
Value comparisonResult(std::string_view op, Rewrite rewrite, Value result, Negate negate,
                       CompareZero compareZero) {
    if (rewrite == Rewrite::none || op == "==") return result;
    if (op == "!=") return negate(result);
    // A reversed spaceship compares as 0 op (rhs <=> lhs), which also
    // preserves partial ordering.
    return compareZero(result, rewrite == Rewrite::reversed);
}

inline bool scalarThreeWay(Types& types, Ty first, Ty second) {
    auto a = types.plain(first), b = types.plain(second);
    if (a->dataPointer() && b->dataPointer()) return true;
    if (a == b) return a->numeric() || a->tag == Tag::Enum;
    if (a == types.boolean || b == types.boolean) return false;
    if ((a->tag == Tag::Enum && (b->tag == Tag::Enum || b == types.real)) ||
        (b->tag == Tag::Enum && a == types.real))
        return false;
    return a->numeric() && b->numeric();
}

} // namespace advcc::cpp
