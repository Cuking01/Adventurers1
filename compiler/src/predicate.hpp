#pragma once

#include "advcc/ir.hpp"

namespace advcc::ir {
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
