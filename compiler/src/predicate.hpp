#pragma once

#include "advcc/ir.hpp"

namespace advcc::ir {
// The integer comparisons produce zero or all ones, so this is an exact
// bitwise complement. Ordered FP comparisons cannot use this rule for NaN.
constexpr Op inverseComparison(Op op) {
    switch (op) {
    case Op::EQ: return Op::NE;
    case Op::NE: return Op::EQ;
    // Reverse both operands for the four inequalities.
    case Op::SLT: return Op::SLE;
    case Op::SLE: return Op::SLT;
    case Op::ULT: return Op::ULE;
    case Op::ULE: return Op::ULT;
    default: return Op::NOP;
    }
}

// Recognize mask-producing instructions, not arbitrary words used as branch
// conditions. A value of 1 selects just the low bit in a bitwise mux.
constexpr bool fullMask(Op op) {
    switch (op) {
    case Op::EQ:
    case Op::NE:
    case Op::ULT:
    case Op::ULE:
    case Op::SLT:
    case Op::SLE:
    case Op::FEQ:
    case Op::FLT:
    case Op::FLE:
    case Op::FTEST:
    case Op::BTEST:
        return true;
    default:
        return false;
    }
}
} // namespace advcc::ir
