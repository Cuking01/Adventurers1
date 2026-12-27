#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"

#include <algorithm>
#include <compare>
#include <iterator>
#include <map>
#include <numeric>

namespace advcc::ir {
namespace {
enum class Space { global, local, indirect };

struct Address {
    Space space;
    Word index; // absolute global address, frame offset, or SSA pointer ID
    auto operator<=>(const Address&) const = default;
};

struct Cell {
    Id value = none;   // SSA value with exactly the current cell bits
    Id store = none;   // last unobserved write in this block only
    Id barrier = none; // last possible observation at the time of the store
};

using Cells = std::map<Address, Cell>;
using Facts = std::vector<std::pair<Address, Id>>;
constexpr std::size_t maxFacts = 32;

// Reuse an existing definition only when every incoming edge agrees. An
// unprocessed backedge has no facts, so loop headers start conservatively
// empty. A store in a predecessor can remain observable on another path.
Cells incoming(const std::vector<Id>& preds, const std::vector<Facts>& outputs) {
    Cells cells;
    if (preds.empty()) return cells;
    for (const auto& fact : outputs[preds.front()]) {
        auto agrees = [&](Id p) { return std::ranges::binary_search(outputs[p], fact); };
        if (std::ranges::all_of(preds, agrees)) cells.emplace(fact.first, Cell{fact.second});
    }
    return cells;
}

struct Addresses {
    std::vector<Index> offsets;

    explicit Addresses(const Function& f) : offsets(f.locals ? f.nodes.size() : 0, none) {}

    // Fixed fields can still be addressed directly when dynamic subscripts
    // elsewhere prevented scalar replacement. Keep all original objects.
    void note(const Function& f, Id id) {
        if (offsets.empty()) return;
        const auto& n = f.nodes[id];
        if (n.kind == Kind::local) offsets[id] = Index(n.data);
        if (n.kind != Kind::compute || n.type != Type::pointer) return;
        if (n.op == Op::MOV) offsets[id] = offsets[n.inputs[0]];
        if (n.op != Op::ADD && n.op != Op::SUB) return;
        Id base = n.inputs[0], delta = n.inputs[1];
        if (n.op == Op::ADD && offsets[base] == none) std::swap(base, delta);
        if (offsets[base] == none || f.nodes[delta].kind != Kind::constant) return;
        const Word amount = f.nodes[delta].data;
        // Use the VM's modulo-2^64 result, checking before narrowing.
        const Word offset = offsets[base] + (n.op == Op::ADD ? amount : -amount);
        if (offset < f.locals) offsets[id] = Index(offset);
    }

    Address locate(const Function& f, Id id) const {
        if (!offsets.empty() && offsets[id] != none) return {Space::local, offsets[id]};
        if (f.nodes[id].kind == Kind::global) return {Space::global, f.nodes[id].data};
        return {Space::indirect, id};
    }
};

std::vector<std::uint8_t> countUses(const Function& f, const CFG& cfg) {
    std::vector<std::uint8_t> counts(f.nodes.size());
    auto use = [&](Id id) {
        if (counts[id] < 2) ++counts[id];
    };
    for (Id b : cfg.order) {
        const auto& block = f.blocks[b];
        for (Id id : block.code)
            for (Id input : f.nodes[id].inputs)
                use(input);
        const auto& t = block.end;
        if (t.value != none) use(t.value);
        for (const auto* edge : {&t.yes, &t.no})
            for (Id input : edge->arguments)
                use(input);
    }
    return counts;
}
} // namespace

bool simplifyMemory(Function& f) {
    if (std::ranges::none_of(f.nodes,
                             [](const Node& n) { return n.kind == Kind::store || n.kind == Kind::load; }))
        return false;
    const CFG cfg(f);
    const auto uses = countUses(f, cfg);
    auto forward = [&](Id value, Type type, Space space) {
        const auto& source = f.nodes[value];
        if (source.type != type) return false;
        // A second use can force the backend to materialize a temporary
        // instead of folding a load or a direct store into an instruction.
        // A pointer can expose a new address or callback. Indirect stores
        // always have to keep the computed value in a separate slot.
        if ((type == Type::pointer && source.kind != Kind::load) || space == Space::indirect) return true;
        return uses[value] != 1 || (source.kind != Kind::compute && source.kind != Kind::load);
    };
    std::vector<Id> replace(f.nodes.size());
    std::iota(replace.begin(), replace.end(), Id{0});
    std::vector<bool> erase(f.nodes.size());
    std::vector<Facts> outputs(f.blocks.size());
    Addresses addresses(f);
    bool changed = false;
    for (Id b : cfg.order) {
        auto& block = f.blocks[b];
        auto cells = incoming(cfg.predecessors[b], outputs);
        Id barrier = none;
        for (Id id : block.code) {
            auto& n = f.nodes[id];
            for (Id& input : n.inputs)
                input = replace[input];
            if (n.kind != Kind::store && n.kind != Kind::load) {
                if (n.kind == Kind::call || n.kind == Kind::callIndirect || n.kind == Kind::system)
                    cells.clear();
                else if (mayFault(n.op))
                    barrier = id;
                addresses.note(f, id);
                continue;
            }

            const auto addr = addresses.locate(f, n.inputs[0]);
            if (n.kind == Kind::load) {
                auto it = cells.find(addr);
                if (it != cells.end() && forward(it->second.value, n.type, addr.space)) {
                    replace[id] = it->second.value;
                    erase[id] = true;
                } else if (addr.space == Space::indirect) {
                    // A read may observe any write or trap. It cannot change
                    // the values on the normal continuation.
                    barrier = id;
                } else {
                    cells[addr] = {id};
                }
                continue;
            }

            Id value = n.inputs[1];
            if (addr.space == Space::indirect) {
                // Keep this store and its pointer check. Only after it
                // succeeds can the exact same pointer be read safely.
                cells.clear();
                cells[addr] = {value};
                continue;
            }
            // At most one indirect fact exists, sorted last. Any direct
            // store may alias that address.
            if (!cells.empty() && cells.rbegin()->first.space == Space::indirect)
                cells.erase(std::prev(cells.end()));
            auto& cell = cells[addr];
            if (value == cell.value) {
                erase[id] = true;
            } else {
                if (cell.store != none && cell.barrier == barrier) erase[cell.store] = true;
                cell = {value, id, barrier};
            }
        }
        changed |= std::erase_if(block.code, [&](Id id) { return erase[id]; }) != 0;
        auto& t = block.end;
        if (t.value != none) t.value = replace[t.value];
        for (auto* edge : {&t.yes, &t.no})
            for (Id& input : edge->arguments)
                input = replace[input];
        // Bound the cost of long chains and high fan-in joins. All cells
        // still participate in the local pass on large blocks.
        if (cells.size() <= maxFacts && t.yes.block != none) {
            auto& out = outputs[b];
            out.reserve(cells.size());
            for (const auto& [address, cell] : cells)
                out.emplace_back(address, cell.value);
        }
    }
    return changed;
}
} // namespace advcc::ir
