#include "advcc/analysis.hpp"
#include "advcc/compile.hpp"

#include <stdexcept>

namespace advcc {

void pruneFunctions(Compilation& result, std::span<const ir::Index> functionCells) {
    using namespace ir;
    auto& m = result.module;
    if (m.functions.size() >= none) throw std::length_error("IR function index space exhausted");

    // Mark first, then assign new numbers in original declaration order.
    // Keep original cell contents until all relocations have been collected.
    std::vector<Id> index(m.functions.size(), none), work;
    auto mark = [&](Word id) {
        if (id >= index.size()) throw std::invalid_argument("invalid function reference");
        if (index[id] != none) return;
        index[id] = 0;
        work.push_back(Id(id));
    };
    mark(m.entry);
    if (result.initializer != none) mark(result.initializer);
    std::vector<std::pair<Index, Id>> tables;
    for (Index cell : functionCells) {
        if (cell >= m.globals.size()) throw std::invalid_argument("invalid function relocation cell");
        const Word pointer = m.globals[cell];
        if (!pointer) continue;
        const auto target = functionNumber(pointer) - 1;
        mark(target);
        tables.emplace_back(cell, target);
    }

    // Only instructions in live blocks count. Dead node IDs can still carry
    // stale targets after inlining and DCE. Indirect calls take an SSA value,
    // whose symbolic origin is a function node or a registered global cell.
    std::vector<Node*> references;
    std::vector<Block*> unreachable;
    std::size_t kept = 0;
    for (std::size_t i = 0; i < work.size(); ++i) {
        auto& f = m.functions[work[i]];
        const CFG cfg(f);
        for (Id b = 0; b < f.blocks.size(); ++b) {
            auto& block = f.blocks[b];
            if (cfg.position[b] == none) {
                unreachable.push_back(&block);
                continue;
            }
            kept += block.code.size() + 1;
            for (Id id : block.code) {
                Node& node = f.nodes.at(id);
                if (node.kind == Kind::call || node.kind == Kind::function) {
                    mark(node.data);
                    references.push_back(&node);
                }
            }
        }
    }
    if (work.size() == m.functions.size()) return;

    std::size_t before = kept;
    Id next = 0;
    for (Id old = 0; old < index.size(); ++old) {
        if (index[old] == none)
            before += size(m.functions[old]);
        else
            index[old] = next++;
    }
    result.passes.push_back({"<module>", "prune", before, kept});

    // Patch before moving any functions. Entries may be registered more
    // than once and ordinary integer cells can equal any old function ID.
    m.entry = index[m.entry];
    if (result.initializer != none) result.initializer = index[result.initializer];
    for (auto [cell, target] : tables)
        m.globals[cell] = withFunctionNumber(m.globals[cell], index[target] + 1);
    for (auto* ref : references)
        ref->data = index[ref->data];
    for (auto* block : unreachable)
        *block = {}; // keep dead references out of the textual dump
    for (Id old = 0; old < index.size(); ++old)
        if (index[old] != none && index[old] != old) m.functions[index[old]] = std::move(m.functions[old]);
    m.functions.resize(next);
    verify(m);
}
} // namespace advcc
