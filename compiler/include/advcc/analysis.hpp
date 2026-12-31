#pragma once

#include "advcc/ir.hpp"

namespace advcc::ir {

// All potentially faulting arithmetic opcodes. A fault observes earlier
// writes even if the result of this instruction is never used.
constexpr bool integerDivision(Op op) {
    using enum Op;
    return op == UDIV || op == SDIV || op == UREM || op == SREM;
}
constexpr bool mayFault(Op op) {
    return integerDivision(op) || op == Op::F2I || op == Op::F2U;
}

// Same traversal as CFG::order, without constructing the dominator tree.
std::vector<Id> reachableOrder(const Function& fn);

// All edges from reachable blocks. A predecessor is recorded once per edge.
// idom[0] == 0; idom and position for unreachable blocks are none.
struct CFG {
    std::vector<Id> order;    // reverse postorder
    std::vector<Id> position; // index in order
    std::vector<std::vector<Id>> predecessors;
    std::vector<Id> idom;
    std::vector<std::vector<Id>> children; // dominator tree

    explicit CFG(const Function& fn);
    bool dominates(Id a, Id b) const;

  private:
    std::vector<Id> enter, leave; // half-open intervals in dominator tree preorder
};

// Promote nonescaping scalar locals to SSA block arguments and pack the
// remaining storage. Returns the number of promoted cells.
Index promote(Function& fn);

} // namespace advcc::ir
