#pragma once

#include "advcc/optimize.hpp"
#include "advcc/source.hpp"

#include <functional>
#include <span>

namespace advcc {

struct Warning {
    Location location;
    std::string category;
    std::string message;
};

struct CompileOptions {
    std::string entry;         // empty: prefer decide(), otherwise main()
    unsigned optimization = 1; // 0: plain lowering, 1: scalar SSA, 2: additional transforms
    Include include;
    SourceLimits limits;
    std::vector<ir::System> systems; // visible only via matching prototypes in source
    std::string preamble{};          // preprocessing directives before the main source
    std::function<void(const Warning&)> onWarning{};
    bool extraWarnings{}; // unused bindings and switch fallthrough
};

struct Compilation {
    ir::Module module;
    ir::Id initializer = ir::none; // void(), called once per instance before its first decision
    std::vector<ir::PassReport> passes;
    // Retained even at O0 so a caller may optimize and renumber later.
    std::vector<ir::Index> functionCells;
};

// A stored function pointer has a one-based function number in the
// low half. A member function pointer can also carry a signed receiver
// adjustment in the high half. Only a completely zero cell denotes null.
constexpr ir::Index functionNumber(ir::Word pointer) {
    return ir::Index(pointer);
}
constexpr ir::Word withFunctionNumber(ir::Word pointer, ir::Index number) {
    return (pointer & ~ir::Word(ir::none)) | number;
}

// Relink a closed compilation. Cells are zero-based offsets in module.globals
// containing one-based function pointers, e.g. virtual table entries.
// The two-argument form uses exactly the given list, including an empty one.
void pruneFunctions(Compilation& result, std::span<const ir::Index> functionCells);
inline void pruneFunctions(Compilation& result) {
    pruneFunctions(result, result.functionCells);
}

Compilation compile(Source source, const CompileOptions& options = {});

} // namespace advcc
