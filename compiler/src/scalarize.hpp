#pragma once

#include "advcc/ir.hpp"

namespace advcc::ir::detail {

// Preserve raw memory observations across boundaries. The module pass can
// prove that a direct callee only accesses its own stack and direct globals.
// A standalone scalarize(Function&) has no such information.
class AggregatePass {
    const Module* module = nullptr;
    std::vector<bool> mayAccessCaller;
    void analyzeCalls();

  public:
    AggregatePass() = default;
    explicit AggregatePass(const Module& m) : module(&m) {}
    bool barrier(const Node& n);
    bool operator()(Function& f);
};

} // namespace advcc::ir::detail
