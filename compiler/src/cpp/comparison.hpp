#pragma once

#include "ast.hpp"

namespace advcc::cpp {

inline bool orderingOperator(std::string_view op) {
    return op == "<" || op == ">" || op == "<=" || op == ">=" || op == "<=>";
}

inline bool comparisonOperator(std::string_view op) {
    if (op.starts_with("operator")) op.remove_prefix(8);
    return orderingOperator(op) || op == "==" || op == "!=";
}

// A directly viable overload has already won. A reversed spaceship is
// compared as 0 op (rhs <=> lhs), which also preserves partial ordering.
// The operands have already been evaluated in source order.
template<class Value, class Lookup, class Negate, class CompareZero>
std::optional<Value> rewrittenComparison(std::string_view op, Lookup lookup, Negate negate,
                                         CompareZero compareZero) {
    if (op == "==" || op == "!=") {
        auto match = op == "!=" ? lookup("==", false) : std::optional<Value>{};
        if (!match) match = lookup("==", true);
        if (match && op == "!=") return negate(*match);
        return match;
    }
    if (!orderingOperator(op)) return {};
    if (op != "<=>") {
        if (auto direct = lookup("<=>", false)) return compareZero(*direct, false);
    }
    if (auto reverse = lookup("<=>", true)) return compareZero(*reverse, true);
    return {};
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
