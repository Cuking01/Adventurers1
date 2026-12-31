#include "advcc/analysis.hpp"
#include "closed.hpp"

#include <algorithm>
#include <numeric>
#include <stdexcept>

namespace advcc::ir {
namespace {

// Group uses by cell, not by the node which took its address. The frontend
// marks only independent objects as scalars, so packing cannot split an array.
struct Cell {
    bool promotable = true;
    Type type = Type::unit;
    std::vector<Id> definitions;
    std::vector<Id> upwardUses;

    void access(Id block, Type accessType, bool store) {
        if (type != Type::unit && type != accessType) promotable = false;
        type = accessType;
        if (!definitions.empty() && definitions.back() == block) return;
        if (store)
            definitions.push_back(block);
        else if (upwardUses.empty() || upwardUses.back() != block)
            upwardUses.push_back(block);
    }
};

struct Promotion {
    Function& f;
    const CFG cfg;
    std::vector<Cell> cells;
    // Maps local, direct load and direct store nodes to the affected cell.
    std::vector<Id> cellOf;
    std::vector<Index> removed;
    // Entries correspond to the suffix of parameters added by this pass.
    std::vector<std::vector<Id>> phis;

    explicit Promotion(Function& fn)
        : f(fn), cfg(fn), cells(fn.scalars.size()), cellOf(fn.nodes.size(), none), phis(fn.blocks.size()) {}

    void analyze(bool blockLocal) {
        std::sort(f.scalars.begin(), f.scalars.end());
        auto address = [&](Id id) { return f.nodes[id].kind == Kind::local ? cellOf[id] : none; };
        auto escapes = [&](Id value) {
            if (Id cell = address(value); cell != none) cells[cell].promotable = false;
        };
        for (Id b : cfg.order) {
            const auto& block = f.blocks[b];
            for (Id id : block.code) {
                const Node& n = f.nodes[id];
                if (n.kind == Kind::local) {
                    auto pos = std::lower_bound(f.scalars.begin(), f.scalars.end(), n.data);
                    if (pos != f.scalars.end() && *pos == n.data) cellOf[id] = Id(pos - f.scalars.begin());
                } else if (n.kind == Kind::load || n.kind == Kind::store) {
                    const bool store = n.kind == Kind::store;
                    if (store) escapes(n.inputs[1]);
                    Id cell = cellOf[id] = address(n.inputs[0]);
                    if (cell != none)
                        cells[cell].access(b, store ? f.nodes[n.inputs[1]].type : n.type, store);
                } else {
                    for (Id value : n.inputs)
                        escapes(value);
                }
            }
            if (block.end.value != none) escapes(block.end.value);
            for (Id value : block.end.yes.arguments)
                escapes(value);
            for (Id value : block.end.no.arguments)
                escapes(value);
        }
        for (Id c = 0; c < cells.size(); ++c) {
            if (blockLocal && !cells[c].upwardUses.empty()) cells[c].promotable = false;
            if (cells[c].promotable) removed.push_back(f.scalars[c]);
        }
    }

    void insertParameters() {
        // Each join belongs to the dominance frontier of all nodes from a
        // predecessor up to (but excluding) its immediate dominator.
        std::vector<std::vector<Id>> frontier(f.blocks.size());
        for (Id join : cfg.order) {
            if (cfg.predecessors[join].size() < 2) continue;
            for (Id p : cfg.predecessors[join]) {
                for (Id b = p; b != cfg.idom[join]; b = cfg.idom[b]) {
                    if (!frontier[b].empty() && frontier[b].back() == join) break;
                    frontier[b].push_back(join);
                }
            }
        }
        // Pruned SSA: write a new parameter only where some load can still
        // see the incoming value. Reuse the scratch maps via cell-id stamps.
        std::vector<Id> defined(f.blocks.size(), none), live(f.blocks.size(), none);
        for (Id c = 0; c < cells.size(); ++c) {
            auto& cell = cells[c];
            if (!cell.promotable || cell.definitions.empty() || cell.upwardUses.empty()) continue;
            if (std::ranges::all_of(cell.definitions, [&](Id b) { return frontier[b].empty(); })) continue;
            for (Id b : cell.definitions)
                defined[b] = c;
            auto uses = std::move(cell.upwardUses);
            for (Id b : uses)
                live[b] = c;
            for (std::size_t i = 0; i < uses.size(); ++i) {
                for (Id p : cfg.predecessors[uses[i]]) {
                    if (defined[p] == c || live[p] == c) continue;
                    live[p] = c;
                    uses.push_back(p);
                }
            }

            auto& defs = cell.definitions;
            for (std::size_t i = 0; i < defs.size(); ++i) {
                for (Id b : frontier[defs[i]]) {
                    if (live[b] != c || (!phis[b].empty() && phis[b].back() == c)) continue;
                    phis[b].push_back(c);
                    f.parameter(b, cell.type);
                    if (defined[b] != c) {
                        defined[b] = c;
                        defs.push_back(b);
                    }
                }
            }
        }
    }

    Index packed(Index offset) const {
        return offset - Index(std::lower_bound(removed.begin(), removed.end(), offset) - removed.begin());
    }

    void rename() {
        std::vector<Id> replace(f.nodes.size());
        std::iota(replace.begin(), replace.end(), Id{0});
        std::vector<Id> current(cells.size(), none);
        std::vector<std::pair<Id, Id>> undo;
        auto write = [&](Id c, Id value) {
            undo.emplace_back(c, current[c]);
            current[c] = value;
        };
        // An uninitialized read is UB in the dialect. For those paths choose
        // zero of the right type. Defer inserting it until we finish traversal.
        std::vector<Type> zeros;
        auto read = [&](Id c) {
            if (current[c] != none) return current[c];
            Type type = cells[c].type;
            auto it = std::find(zeros.begin(), zeros.end(), type);
            auto index = f.nodes.size() + (it - zeros.begin());
            if (index >= none) throw std::length_error("IR index space exhausted");
            if (it == zeros.end()) zeros.push_back(type);
            return Id(index);
        };
        // Explicit dominator DFS. Each exit restores the parent's definitions
        // so sibling paths never see one another's writes.
        struct Frame {
            Id block;
            std::size_t restore;
        };
        constexpr auto enter = std::size_t(-1);
        std::vector<Frame> stack{{0, enter}};
        while (!stack.empty()) {
            const auto [b, restore] = stack.back();
            stack.pop_back();
            if (restore != enter) {
                while (undo.size() > restore) {
                    const auto [c, value] = undo.back();
                    undo.pop_back();
                    current[c] = value;
                }
                continue;
            }
            stack.push_back({b, undo.size()});
            for (Id child : cfg.children[b])
                stack.push_back({child, enter});

            Block& block = f.blocks[b];
            auto first = block.parameters.size() - phis[b].size();
            for (Id c : phis[b])
                write(c, block.parameters[first++]);
            auto out = block.code.begin();
            for (Id id : block.code) {
                auto& n = f.nodes[id];
                for (Id& value : n.inputs)
                    value = replace[value];
                Id c = cellOf[id];
                if (c != none && cells[c].promotable) {
                    if (n.kind == Kind::store)
                        write(c, n.inputs[1]);
                    else if (n.kind == Kind::load)
                        replace[id] = read(c);
                    continue;
                }
                if (n.kind == Kind::local) n.data = packed(Index(n.data));
                *out++ = id;
            }
            block.code.erase(out, block.code.end());

            auto edge = [&](Edge& e) {
                if (e.block == none) return;
                for (auto& value : e.arguments)
                    value = replace[value];
                for (Id c : phis[e.block])
                    e.arguments.push_back(read(c));
            };
            if (block.end.value != none) block.end.value = replace[block.end.value];
            edge(block.end.yes);
            edge(block.end.no);
        }
        std::vector<Id> constants;
        for (Type type : zeros) {
            constants.push_back(Id(f.nodes.size()));
            f.nodes.push_back({Kind::constant, type, 0});
        }
        auto& entry = f.blocks.front().code;
        entry.insert(entry.begin(), constants.begin(), constants.end());

        std::erase_if(f.scalars,
                      [&](Index slot) { return std::binary_search(removed.begin(), removed.end(), slot); });
        for (Index& slot : f.scalars)
            slot = packed(slot);
        f.locals -= Index(removed.size());
    }
};

Index promoteSelected(Function& fn, bool blockLocal) {
    if (fn.scalars.empty()) return 0;
    Promotion pass(fn);
    pass.analyze(blockLocal);
    if (pass.removed.empty()) return 0;
    if (!blockLocal) pass.insertParameters();
    pass.rename();
    return Index(pass.removed.size());
}
} // namespace

Index promote(Function& fn) {
    return promoteSelected(fn, false);
}

Index detail::promoteBlockLocals(Function& fn) {
    return promoteSelected(fn, true);
}

} // namespace advcc::ir
