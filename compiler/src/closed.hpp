#pragma once

#include "advcc/compile.hpp"

namespace advcc::ir::detail {

// Only run after all objects have been linked, with a known set of roots.
// Public IR optimization preserves every standalone function's signature.
void finishProgram(Compilation& result);

// Shared by regular IR optimization and closed-program cleanup. Neither
// pass assumes a closed set of callers or changes the signature of a function.
void resolveCallbacks(Module& m, std::vector<PassReport>& reports);
void retryTailCalls(Module& m, std::vector<PassReport>& reports);

} // namespace advcc::ir::detail
