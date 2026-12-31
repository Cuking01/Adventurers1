#pragma once

#include "vm.hpp"

// Diagnostic builds only. A benchmark can observe one synchronous invocation
// without changing Options, the program, its budget, or any guest address.
namespace adventure::vm {
struct Trace {
    virtual void enter(Index function, Index depth, Index stackWords) = 0;
    virtual void step(Index pc) = 0;
    virtual void beforeSystem(Word number, Word fee, std::span<const Word> input) = 0;
    virtual void afterSystem(Word result, std::span<const Word> output) = 0;
    static thread_local Trace* current;
protected:
    ~Trace() = default;
};
} // namespace adventure::vm
