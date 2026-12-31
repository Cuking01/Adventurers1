#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "closed.hpp"
#include "opcodes.hpp"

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

// An unconditional fill of local[start, limit) kills earlier unobserved
// stores to those cells. Keep the loop itself. In particular, preserve any
// other uses of the counter and the last values of loop-carried arguments.
void discardBeforeFill(const Function& f, const CFG& cfg, Id pre, const Addresses& addresses,
                       std::vector<bool>& erase) {
    const auto& entry = f.blocks[pre].end;
    if (f.blocks[pre].code.empty() || entry.kind != End::jump) return;
    Id header = entry.yes.block;
    const auto& h = f.blocks[header];
    if (h.end.kind != End::branch || cfg.predecessors[header].size() != 2) return;
    Id body = h.end.yes.block;
    const auto& back = f.blocks[body].end;
    if (body == pre || cfg.predecessors[body].size() != 1 || back.kind != End::jump ||
        back.yes.block != header)
        return;

    // The front end normalizes a comparison mask with integer NEG.
    const auto& condition = f.nodes[h.end.value];
    const auto& test =
        condition.kind == Kind::compute && condition.op == Op::NEG ? f.nodes[condition.inputs[0]] : condition;
    if (test.kind != Kind::compute || (test.op != Op::ULT && test.op != Op::SLT)) return;
    Id i = test.inputs[0];
    auto it = std::ranges::find(h.parameters, i);
    if (it == h.parameters.end()) return;
    auto pos = std::size_t(it - h.parameters.begin());
    const auto& start = f.nodes[entry.yes.arguments[pos]];
    const auto& limit = f.nodes[test.inputs[1]];
    const auto& step = f.nodes[back.yes.arguments[pos]];
    if (start.kind != Kind::constant || limit.kind != Kind::constant || start.data >= limit.data ||
        step.kind != Kind::compute || step.op != Op::ADD)
        return;
    Id x = step.inputs[0], y = step.inputs[1];
    if (x != i) std::swap(x, y);
    if (x != i || f.nodes[y].kind != Kind::constant || f.nodes[y].data != 1) return;

    // std::array can copy a signed counter into an unsigned subscript.
    auto subscript = [&](Id id) {
        const auto& n = f.nodes[id];
        return id == i || (n.kind == Kind::compute && n.op == Op::MOV && n.inputs[0] == i);
    };
    // Validate every destination first. A later read, call or fault could
    // observe earlier stores even if it belongs to a different array.
    std::vector<Word> offsets;
    for (Id b : {header, body}) {
        for (Id id : f.blocks[b].code) {
            const auto& n = f.nodes[id];
            if (n.kind == Kind::constant || n.kind == Kind::local ||
                (n.kind == Kind::compute && !mayFault(n.op)))
                continue;
            if (b != body || n.kind != Kind::store) return;
            const auto& address = f.nodes[n.inputs[0]];
            if (address.kind != Kind::compute || address.op != Op::ADD) return;
            Id index = address.inputs[0], base = address.inputs[1];
            if (!subscript(index)) std::swap(index, base);
            if (!subscript(index)) return;
            // A field may have a fixed offset computed in the preheader.
            Word offset = f.nodes[base].kind == Kind::local ? f.nodes[base].data : addresses.offsets[base];
            // This also bounds signed limits and rules out counter wraparound.
            if (offset >= f.locals || limit.data > f.locals - offset) return;
            offsets.push_back(offset);
        }
    }
    if (offsets.empty()) return;
    std::ranges::sort(offsets);

    // Scan backwards only to the last possible observation. Equal-width
    // fill ranges can overlap. Test the rightmost start <= this cell.
    const auto& code = f.blocks[pre].code;
    for (auto node = code.rbegin(); node != code.rend(); ++node) {
        const auto& n = f.nodes[*node];
        if (n.kind == Kind::load || n.kind == Kind::call || n.kind == Kind::callIndirect ||
            n.kind == Kind::system || (n.kind == Kind::compute && mayFault(n.op)))
            break;
        if (n.kind != Kind::store) continue;
        auto destination = addresses.locate(f, n.inputs[0]);
        if (destination.space == Space::indirect) break;
        if (destination.space != Space::local || destination.index < start.data) continue;
        auto upper = std::ranges::upper_bound(offsets, destination.index - start.data);
        if (upper != offsets.begin() && destination.index < *std::prev(upper) + limit.data)
            erase[*node] = true;
    }
}
} // namespace

bool simplifyFills(Function& f) {
    if (!f.locals || f.blocks.size() < 3) return false;
    CFG cfg(f);
    Addresses addresses(f);
    std::vector<bool> erase(f.nodes.size());
    bool changed = false;
    for (Id b : cfg.order) {
        auto& code = f.blocks[b].code;
        for (Id id : code)
            addresses.note(f, id);
        discardBeforeFill(f, cfg, b, addresses, erase);
        changed |= std::erase_if(code, [&](Id id) { return erase[id]; }) != 0;
    }
    return changed;
}

bool simplifyMemory(Function& f) {
    if (std::ranges::none_of(f.nodes,
                             [](const Node& n) { return n.kind == Kind::store || n.kind == Kind::load; }))
        return false;
    const CFG cfg(f);
    const auto uses = countUses(f, cfg);
    auto forward = [&](Id value, Type type, Space space) {
        const auto& source = f.nodes[value];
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
                    auto& cell = it->second;
                    Id source = cell.value;
                    // A one-word copy can have a different SSA type. MOV
                    // preserves bits, including a NaN payload or symbolic
                    // address. Strip an earlier cast when the type changes
                    // back, without moving the original definition.
                    if (f.nodes[source].type != n.type && f.nodes[source].op == Op::MOV)
                        source = f.nodes[source].inputs[0];
                    if (f.nodes[source].type == n.type) {
                        replace[id] = source;
                        erase[id] = true;
                    } else {
                        n = {Kind::compute, n.type, 0, {source}, Op::MOV};
                        addresses.note(f, id);
                        changed = true;
                    }
                    cell.value = replace[id];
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
                // An identical SSA address is checked by either store.
                // A repeated value needs only the first check. Otherwise
                // the first write can disappear only before an observation:
                // an indirect read or arithmetic fault advances the barrier,
                // and a direct read adds a possibly aliasing cell to the map.
                if (!cells.empty() && cells.rbegin()->first == addr) {
                    const auto& old = cells.rbegin()->second;
                    if (old.value == value) {
                        erase[id] = true;
                        continue;
                    }
                    if (old.store != none && old.barrier == barrier && cells.size() == 1)
                        erase[old.store] = true;
                }
                cells.clear();
                cells[addr] = {value, id, barrier};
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

namespace {
// Symbolic cells include writable function pointers as well as dispatch
// tables. A table entry is followed by an integer receiver adjustment.
// Adjacency is only a profitability filter: each cell needs its own proof.
struct Dispatch {
    enum class CellKind : std::uint8_t { other, function, adjustment };
    const Module& m;
    std::vector<CellKind> cells; // one-based, as in Kind::global

    explicit Dispatch(const Module& module) : m(module), cells(m.globals.size() + 1) {}

    bool analyze(std::span<const Index> symbols) {
        for (std::size_t i : symbols) {
            if (i >= m.globals.size()) return false;
            cells[i + 1] = CellKind::function;
            if (i + 2 < cells.size() && cells[i + 2] == CellKind::other) cells[i + 2] = CellKind::adjustment;
        }
        // Inspect all potential callees, including indirect targets and
        // initialization. Frame-relative writes are private to their
        // invocation. Any unresolved destination invalidates the proof.
        for (const auto& f : m.functions) {
            Addresses addresses(f);
            for (Id b : reachableOrder(f)) {
                for (Id id : f.blocks[b].code) {
                    const auto& n = f.nodes[id];
                    if (n.kind == Kind::system) return false;
                    if (n.kind == Kind::store) {
                        auto a = addresses.locate(f, n.inputs[0]);
                        if (a.space == Space::indirect) return false;
                        if (a.space == Space::global) cells[a.index] = CellKind::other;
                    }
                    addresses.note(f, id);
                }
            }
        }
        return true;
    }

    // Packed member pointers retain their high half on relocation. Only
    // materialize the two projections, never an unrelocatable numeric ID.
    bool unpack(const Function& f, Node& n) const {
        if (n.op != Op::AND && n.op != Op::SAR && n.op != Op::SHR) return false;
        const auto& value = f.nodes[n.inputs[0]];
        const auto& arg = f.nodes[n.inputs[1]];
        if (value.kind != Kind::load || value.type != Type::pointer || arg.kind != Kind::constant)
            return false;
        const auto& ptr = f.nodes[value.inputs[0]];
        if (ptr.kind != Kind::global || cells[ptr.data] != CellKind::function) return false;
        Word bits = m.globals[ptr.data - 1];
        Index index = functionNumber(bits);
        if (!index || index > m.functions.size()) return false;
        if (n.op == Op::AND) {
            if (arg.data != none || n.type != Type::pointer) return false;
            n = {Kind::function, n.type, index - 1};
        } else {
            if (arg.data != 32) return false;
            n = {Kind::constant, n.type, *adventure::vm::evaluate(n.op, bits, arg.data)};
        }
        return true;
    }

    bool load(Node& n, Word address) const {
        Word bits = m.globals[address - 1];
        if (cells[address] == CellKind::function && n.type == Type::pointer && bits &&
            bits <= m.functions.size())
            n = {Kind::function, n.type, bits - 1};
        else if (cells[address] == CellKind::adjustment && n.type == Type::i64)
            n = {Kind::constant, n.type, bits};
        else
            return false;
        return true;
    }

    bool rewrite(Function& f) const {
        const CFG cfg(f);
        struct Definition {
            Id block = none;
            Id store = none;
            Word table = 0;
        };
        std::map<Word, Definition> local;
        Addresses addresses(f);
        // Count writes to the actual stack offset, including aliases. A
        // sole store of a global address can supply later iterations if
        // it dominates the read. Check the global's contents separately.
        for (Id b : cfg.order)
            for (Id id : f.blocks[b].code) {
                const auto& n = f.nodes[id];
                addresses.note(f, id);
                if (n.kind != Kind::store) continue;
                auto a = addresses.locate(f, n.inputs[0]);
                if (a.space != Space::local) continue;
                const auto& value = f.nodes[n.inputs[1]];
                auto [it, first] = local.try_emplace(a.index);
                if (first && value.kind == Kind::global && cells[value.data] == CellKind::function)
                    it->second = {b, id, value.data};
                else
                    it->second = {};
            }

        bool changed = false;
        std::vector<bool> seen(f.nodes.size());
        for (Id b : cfg.order)
            for (Id id : f.blocks[b].code) {
                auto& n = f.nodes[id];
                seen[id] = true;
                if (n.kind == Kind::compute) {
                    if (n.op == Op::ADD && n.type == Type::pointer) {
                        const auto& base = f.nodes[n.inputs[0]];
                        const auto& delta = f.nodes[n.inputs[1]];
                        if (base.kind == Kind::global && delta.kind == Kind::constant &&
                            delta.data <= m.globals.size() - base.data) {
                            n = {Kind::global, n.type, base.data + delta.data};
                            changed = true;
                        }
                    } else
                        changed |= unpack(f, n);
                } else if (n.kind == Kind::load) {
                    auto a = addresses.locate(f, n.inputs[0]);
                    if (a.space == Space::global)
                        changed |= load(n, a.index);
                    else if (a.space == Space::local && n.type == Type::pointer) {
                        auto it = local.find(a.index);
                        if (it == local.end()) continue;
                        const auto& source = it->second;
                        if (source.store == none || !seen[source.store] || !cfg.dominates(source.block, b))
                            continue;
                        n = {Kind::global, n.type, source.table};
                        changed = true;
                    }
                }
            }
        return changed;
    }
};
} // namespace

bool detail::foldDispatch(Module& m, std::span<const Index> symbols, std::vector<PassReport>& reports) {
    if (symbols.empty()) return false;
    Dispatch pass(m);
    if (!pass.analyze(symbols)) return false;
    bool changed = false;
    for (auto& f : m.functions) {
        if (std::ranges::find(f.nodes, Kind::callIndirect, &Node::kind) == f.nodes.end()) continue;
        // A derived constructor often overwrites its base's table pointer
        // before the first call. Let ordinary forwarding remove that store.
        auto before = size(f);
        if (simplifyMemory(f)) reports.push_back({f.name, "memory", before, size(f)});
        if (pass.rewrite(f)) {
            const auto count = size(f);
            reports.push_back({f.name, "dispatch", count, count});
            changed = true;
        }
    }
    return changed;
}
} // namespace advcc::ir
