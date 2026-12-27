#pragma once

#include "advcc/ir.hpp"

namespace advcc::ir {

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
