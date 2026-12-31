#pragma once

#include "advcc/compile.hpp"

namespace advcc::ir::detail {

// Only run after all objects have been linked, with a known set of roots.
// Public IR optimization preserves every standalone function's signature.
void finishProgram(Compilation& result);

// Only a completed object graph has a definitive function-cell list.
// Public IR optimization passes an empty span and infers no global values.
void optimizeProgram(Compilation& result, unsigned level);
// The module was verified and the pass changed only this function's
// body. Changes to signatures, symbols or module state require verify().
void verifyBody(const Module& m, const Function& f);
bool foldDispatch(Module& m, std::span<const Index> cells, std::vector<PassReport>& reports);
void optimizeCalls(Module& m, std::vector<PassReport>& reports, std::span<const Index> cells);
// Return the callers that need another local cleanup, in processing order.
std::vector<Id> inlineSmallLeaves(Module& m, std::vector<PassReport>& reports, std::span<const Index> cells);
void simplifyFunction(const Module& m, Function& f, std::vector<PassReport>& reports);
// Remove only cells whose reads are defined within their own block.
Index promoteBlockLocals(Function& f);

// Clean up specialized arguments and inline newly resolved leaf callbacks.
void optimizeSpecializedCalls(Compilation& result, bool callbacks);

// Shared by regular IR optimization and closed-program cleanup.
void retryTailCalls(Module& m, std::vector<PassReport>& reports);

} // namespace advcc::ir::detail
