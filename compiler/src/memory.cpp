#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"

#include <algorithm>
#include <map>
#include <numeric>

namespace advcc::ir {
namespace {
struct Cell {
    Id value = none; // SSA value with exactly the current cell bits
    Id store = none; // last unobserved write, removable only upon overwrite
};
} // namespace

bool simplifyMemory(Function& f) {
    // Only SSA replacements flow between blocks. In reverse postorder each
    // definition is visited before its uses, including successor edge args.
    const CFG cfg(f);
    std::vector<Id> replace(f.nodes.size());
    std::iota(replace.begin(), replace.end(), Id{0});
    std::vector<bool> erase(f.nodes.size());
    bool changed = false;
    for (Id b : cfg.order) {
        auto& block = f.blocks[b];
        // Direct globals and direct frame cells are valid, separate ranges.
        // Multiple address nodes for the same cell must share one history.
        std::map<std::pair<Kind, Word>, Cell> cells;
        for (Id id : block.code) {
            auto& n = f.nodes[id];
            for (Id& input : n.inputs)
                input = replace[input];
            if (n.kind != Kind::store && n.kind != Kind::load) {
                if (n.kind == Kind::call || n.kind == Kind::callIndirect || n.kind == Kind::system ||
                    mayFault(n.op))
                    cells.clear();
                continue;
            }

            const auto& address = f.nodes[n.inputs[0]];
            if (address.kind != Kind::global && address.kind != Kind::local) {
                // Even a read through an arbitrary pointer can observe an
                // earlier store or trap before a later overwrite.
                cells.clear();
                continue;
            }
            auto& cell = cells[{address.kind, address.data}];
            if (n.kind == Kind::load) {
                if (cell.value != none && f.nodes[cell.value].type == n.type) {
                    replace[id] = cell.value;
                    erase[id] = true;
                } else {
                    // A real load observes any pending store. A forwarded
                    // load above just reuses its SSA value.
                    cell = {id, none};
                }
            } else {
                Id value = n.inputs[1];
                if (value == cell.value) {
                    erase[id] = true; // already stored, including a load written back as-is
                } else {
                    if (cell.store != none) erase[cell.store] = true;
                    cell = {value, id};
                }
            }
        }
        changed |= std::erase_if(block.code, [&](Id id) { return erase[id]; }) != 0;
        auto& t = block.end;
        if (t.value != none) t.value = replace[t.value];
        for (auto* edge : {&t.yes, &t.no})
            for (Id& input : edge->arguments)
                input = replace[input];
    }
    return changed;
}

} // namespace advcc::ir
