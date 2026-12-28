#pragma once

#include "advcc/ir.hpp"

namespace advcc::ir {

// After promotion. All passes preserve function indices, ABI and global
// storage. The counts here are IR counts, not VM instruction costs.
struct PassReport {
    std::string function;
    std::string pass;
    std::size_t before;
    std::size_t after;
};

std::size_t size(const Function& fn);
void simplify(Module& m, std::vector<PassReport>& reports);
// One bottom-up pass over direct calls. optimizeCalls additionally resolves
// known indirect targets and replaces simple self-tail recursion with loops.
void inlineCalls(Module& m, std::vector<PassReport>& reports);
void optimizeCalls(Module& m, std::vector<PassReport>& reports);
// Trial-expand fixed local array loops before combine and LICM.
void unrollLocalLoops(Module& m, std::vector<PassReport>& reports);
void combine(Module& m, std::vector<PassReport>& reports);
bool scalarize(Function& f);
bool simplifyCFG(Function& f);
bool selectValues(Function& f);
bool hoistInvariants(Function& f);
bool simplifyMemory(Function& f);
// Remove overwritten local initialization only after the full unroll trial.
bool simplifyFills(Function& f);
bool simplifyRanges(Function& f);
std::vector<PassReport> optimize(Module& m, unsigned level);

} // namespace advcc::ir
