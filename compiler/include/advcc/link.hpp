#pragma once

#include "advcc/compile.hpp"

#include <map>

namespace advcc {

// Link symbols are explicit. Unlisted definitions stay local to one copy of
// the object. Each imported symbol names a placeholder of the correct shape.
enum class SymbolKind { function, data };
struct Symbol {
    std::string name;
    SymbolKind kind;
    ir::Index index;  // zero-based function ID, or one-based global address
    ir::Index cells;  // zero for functions, data width otherwise
    std::string type; // language ABI key, includes qualifiers and indirection
    bool imported{};
    // Non-null function arguments in the ABI type, in key traversal order.
    // Resolve each local name through the instance's bindings before
    // comparing it. Never put a translation unit's function ID in the key.
    std::vector<std::string> typeFunctions{};
};

struct Object {
    ir::Module module; // pre-optimization IR; module.entry is ignored
    ir::Id initializer = ir::none;
    std::vector<Symbol> symbols;
    // Zero-based indices of global cells with one-based symbolic values.
    // Ordinary integer cells are never relocated. Zero denotes null.
    // Function relocation preserves the upper half (see functionNumber).
    std::vector<ir::Index> functionCells;
    std::vector<ir::Index> globalCells;
    // Rebase the preceding word, then add one. The numeric end address
    // itself may name a different object or be outside this module.
    std::vector<ir::Index> pastEndCells{};
};

struct LinkTarget {
    std::string instance;
    std::string symbol;
};

struct LinkInstance {
    std::string name;
    const Object* object;
    std::map<std::string, LinkTarget> bindings{}; // local import name -> remote export
};

// Compile an independent translation unit. The options entry and optimization
// are deferred to link(). Exported names must identify unique definitions.
// External data and body-less external function declarations are imports.
Object compileObject(Source source, std::span<const std::string> exports, const CompileOptions& options = {});

// The instance list fixes physical layout. Initialization additionally
// respects dependencies. This produces a normal closed, optimized program.
Compilation link(std::span<const LinkInstance> instances, const LinkTarget& entry, unsigned optimization = 1);

} // namespace advcc
