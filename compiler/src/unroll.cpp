#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "opcodes.hpp"

#include <algorithm>
#include <array>
#include <numeric>
#include <optional>
#include <utility>

namespace advcc::ir {
namespace {

// Each trial is a standalone single-function module. Do not copy unrelated
// symbols or speculate through external code. The local initialization mask
// in initialized() below has one bit for each allowed cell.
bool candidate(const Function& f) {
    if (!f.locals || f.locals > 64 || f.blocks.size() < 2 || f.blocks.size() > 32 || f.nodes.size() > 512)
        return false;
    const CFG cfg(f);
    bool cycle = false, reads = false, writes = false;
    for (Id b : cfg.order) {
        for (Id p : cfg.predecessors[b])
            cycle |= cfg.position[p] >= cfg.position[b];
        for (Id id : f.blocks[b].code) {
            switch (f.nodes[id].kind) {
            case Kind::constant:
            case Kind::compute:
            case Kind::local:
            case Kind::global:
                break;
            case Kind::store:
                writes = true;
                break;
            case Kind::load:
                reads = true;
                break;
            default:
                return false;
            }
        }
    }
    return cycle && reads && writes;
}

// Resolve arithmetic only on actual constants. Abandon the whole trial on
// any possible fault, including a zero divisor on a later iteration.
bool evaluate(const Function& out, Node& n) {
    std::array<Word, 3> v{};
    for (std::size_t i = 0; i < n.inputs.size(); ++i) {
        const auto& arg = out.nodes[n.inputs[i]];
        if (arg.kind != Kind::constant) {
            if (!mayFault(n.op)) return true;
            if (!integerDivision(n.op)) return false;
            const auto& rhs = out.nodes[n.inputs[1]];
            return rhs.kind == Kind::constant && rhs.data != 0;
        }
        v[i] = arg.data;
    }
    auto bits = adventure::vm::evaluate(n.op, v[0], v[1], v[2], Index(n.data));
    if (!bits) return false;
    n = {Kind::constant, n.type, *bits};
    return true;
}

struct SimpleLoop {
    Id header, body, exit;
};

// A unique entry, test, body and exit let both transformations count
// precisely how many times the lowered backward edge can be taken.
std::optional<SimpleLoop> simpleLoop(const Function& f) {
    const auto& entry = f.blocks[0].end;
    if (entry.kind != End::jump) return {};
    Id header = entry.yes.block;
    const auto& guard = f.blocks[header].end;
    if (guard.kind != End::branch) return {};
    Id body = guard.yes.block, exit = guard.no.block;
    if (f.blocks[body].end.kind == End::ret) std::swap(body, exit);
    const auto& back = f.blocks[body].end;
    if (!body || back.kind != End::jump || back.yes.block != header || f.blocks[exit].end.kind != End::ret)
        return {};
    return SimpleLoop{header, body, exit};
}

// In this particular layout the first test was skipped. Every instruction
// runs once, and only the interval ending in the backward branch repeats.
// Do not guess a cost when there are any extra edges.
std::size_t budget(const adventure::vm::Program& p, unsigned trips) {
    std::size_t cycle = 0;
    for (std::size_t pc = 0; pc < p.code.size(); ++pc) {
        const auto& i = p.code[pc];
        if (i.op == Op::JMP || (i.op == Op::RET && pc + 1 != p.code.size())) return 0;
        if (!adventure::vm::isConditionalJump(i.op)) continue;
        if (cycle || i.extra >= pc) return 0;
        cycle = pc + 1 - i.extra;
    }
    return cycle ? p.code.size() + cycle * (trips - 1) : 0;
}

// Record one exact execution path. Never branch on loads, addresses or
// arguments. Nine visits allow a final exit test for an eight-trip loop.
bool trace(const Function& f, Function& out, unsigned& trips) {
    std::vector<Id> values(f.nodes.size(), none), args;
    std::vector<unsigned> visits(f.blocks.size());
    for (Id p : f.blocks[0].parameters)
        values[p] = out.parameter(0, f.nodes[p].type);
    bool repeated = false;
    Id b = 0;
    for (unsigned steps = 0; steps < 48; ++steps) {
        const auto& block = f.blocks[b];
        if (++visits[b] > 9 || out.nodes.size() + block.code.size() > 256) return false;
        repeated |= visits[b] > 1;
        for (Id id : block.code) {
            Node n = f.nodes[id];
            for (Id& x : n.inputs)
                x = values[x];
            if (n.kind == Kind::compute && !evaluate(out, n)) return false;
            values[id] = out.emit(0, std::move(n));
        }
        const auto& t = block.end;
        if (t.kind == End::ret) {
            out.ret(0, t.value == none ? none : values[t.value]);
            if (auto loop = simpleLoop(f)) trips = visits[loop->body];
            return repeated;
        }
        const auto* edge = &t.yes;
        if (t.kind == End::branch) {
            const auto& condition = out.nodes[values[t.value]];
            if (condition.kind != Kind::constant) return false;
            if (!condition.data) edge = &t.no;
        } else if (t.kind != End::jump)
            return false;
        // Edge arguments are parallel assignments. Snapshot all of them
        // before overwriting any loop parameter, including on a self-edge.
        args.clear();
        for (Id arg : edge->arguments)
            args.push_back(values[arg]);
        b = edge->block;
        for (std::size_t i = 0; i < args.size(); ++i)
            values[f.blocks[b].parameters[i]] = args[i];
    }
    return false;
}

// After scalarize(), every access is a direct local or global. Do not
// materialize the promotion pass's zero fallback on an uninitialized path.
bool initialized(const Function& g) {
    Word stored = 0;
    for (Id id : g.blocks[0].code) {
        const auto& n = g.nodes[id];
        if (n.kind != Kind::load && n.kind != Kind::store) continue;
        const auto& p = g.nodes[n.inputs[0]];
        if (p.kind == Kind::global) continue;
        if (p.kind != Kind::local) return false;
        const Word bit = Word{1} << p.data;
        if (n.kind == Kind::store)
            stored |= bit;
        else if (!(stored & bit))
            return false;
    }
    return true;
}

// Compare the real instruction stream and frame after the remaining O2
// passes. Keep all speculative changes confined to private copies.
adventure::vm::Program lowered(const Function& f, const std::vector<Word>& globals = {}) {
    Module m;
    m.globals = globals;
    m.functions.push_back(f);
    std::vector<PassReport> scratch;
    combine(m, scratch);
    hoistInvariants(m.functions[0]);
    return lower(m);
}

bool unroll(Function& f, const std::vector<Word>& globals) {
    Module trial;
    trial.globals = globals;
    auto& g = trial.functions.emplace_back(f.name, f.result);
    g.locals = f.locals;
    g.scalars = f.scalars;
    unsigned trips = 0;
    if (!trace(f, g, trips) || !scalarize(g) || !initialized(g) || !promote(g) || g.locals) return false;
    std::vector<PassReport> scratch;
    simplify(trial, scratch);
    const auto old = lowered(f, globals), next = lowered(g, globals);
    const auto code = next.code.size(), oldCode = old.code.size();
    const auto slots = next.functions[0].slots, oldSlots = old.functions[0].slots;
    if (slots > oldSlots || (slots == oldSlots && code >= oldCode)) return false;
    // A fused indexed access can save one static instruction but still
    // repeat several times. Allow at most that one instruction when
    // scalarization shrinks the frame and at least halves execution cost.
    if (code > oldCode) {
        if (code != oldCode + 1 || trips < 2 || budget(old, trips) < 2 * code) return false;
        // The retained loop can still lose its initializers in simplifyFills.
        // If so, these costs cannot justify the one-instruction exception.
        auto retained = f;
        if (simplifyFills(retained)) return false;
    }
    f = std::move(g);
    return true;
}

// A scalarized update of two alternating states often needs only one
// of the two final phases. Grouping consecutive iterations exposes the
// independent recurrences to DCE and can remove cyclic backedge copies.
struct Counted {
    Id header{}, body{};
    unsigned trips{};
};

Counted counted(const Function& f) {
    const auto& entry = f.blocks[0].end;
    if (f.locals || f.nodes.size() > 512 || f.blocks.size() > 32) return {};
    auto loop = simpleLoop(f);
    if (!loop) return {};
    const auto [header, body, exit] = *loop;
    const auto& h = f.blocks[header];
    if (h.parameters.size() < 3) return {};
    const auto& back = f.blocks[body].end;
    for (Id b : {Id{0}, header, body, exit}) {
        for (Id id : f.blocks[b].code) {
            const auto& n = f.nodes[id];
            if (n.kind != Kind::constant && (n.kind != Kind::compute || mayFault(n.op))) return {};
        }
    }

    // The guard compares this header's own block parameter with a literal.
    // Simulate only the counter, in VM words, including its wraparound.
    const auto& guard = f.nodes[h.end.value];
    if (guard.kind != Kind::compute || (guard.op != Op::ULT && guard.op != Op::ULE && guard.op != Op::SLT &&
                                        guard.op != Op::SLE && guard.op != Op::EQ && guard.op != Op::NE))
        return {};
    Id counter = guard.inputs[0], limit = guard.inputs[1];
    const bool reversed = f.nodes[counter].kind == Kind::constant;
    if (reversed) std::swap(counter, limit);
    auto it = std::ranges::find(h.parameters, counter);
    if (it == h.parameters.end() || f.nodes[limit].kind != Kind::constant) return {};
    auto index = std::size_t(it - h.parameters.begin());
    const auto& start = f.nodes[entry.yes.arguments[index]];
    const auto& step = f.nodes[back.yes.arguments[index]];
    if (start.kind != Kind::constant || step.kind != Kind::compute ||
        (step.op != Op::ADD && step.op != Op::SUB))
        return {};
    Id p = step.inputs[0], delta = step.inputs[1];
    if (step.op == Op::ADD && p != counter) std::swap(p, delta);
    if (p != counter || f.nodes[delta].kind != Kind::constant) return {};
    Word bound = f.nodes[limit].data;
    Word stride = f.nodes[delta].data;
    if (step.op == Op::SUB) stride = -stride;
    Word x = start.data;
    for (unsigned n = 0; n <= 64; ++n, x += stride) {
        auto test = adventure::vm::evaluate(guard.op, reversed ? bound : x, reversed ? x : bound);
        if (!test) return {};
        if (bool(*test) != (body == h.end.yes.block)) return {header, body, n};
    }
    return {};
}

bool pairIterations(Function& f, Counted loop) {
    Module trial;
    auto& g = trial.functions.emplace_back(f);
    std::vector<Id> values(f.nodes.size());
    // Snapshot the incoming arguments before resolving parameter cycles.
    auto append = [&](Id dest, const Edge& edge) {
        const auto& block = f.blocks[edge.block];
        auto args = edge.arguments;
        for (Id& id : args)
            id = values[id];
        for (std::size_t i = 0; i < args.size(); ++i)
            values[block.parameters[i]] = args[i];
        for (Id id : block.code) {
            Node n = f.nodes[id];
            for (Id& input : n.inputs)
                input = values[input];
            values[id] = g.emit(dest, std::move(n));
        }
    };
    auto extend = [&](Id dest) {
        std::iota(values.begin(), values.end(), Id{0});
        auto& end = g.blocks[dest].end;
        end = {};
        append(dest, f.blocks[dest].end.yes);
        const auto& guard = f.blocks[loop.header].end;
        append(dest, guard.yes.block == loop.body ? guard.yes : guard.no);
        end = f.blocks[loop.body].end;
        for (Id& arg : end.yes.arguments)
            arg = values[arg];
    };
    // Peel the first iteration for an odd count. The remaining loop
    // enters the body an even number of times on every execution.
    if (loop.trips % 2) extend(0);
    extend(loop.body);

    std::vector<PassReport> scratch;
    simplify(trial, scratch);
    const auto old = lowered(f), next = lowered(g);
    if (next.code.size() > old.code.size() || next.functions[0].slots > old.functions[0].slots) return false;
    auto cost = budget(next, loop.trips / 2);
    if (!cost || cost >= budget(old, loop.trips)) return false;
    f = std::move(g);
    return true;
}
} // namespace

void unrollLocalLoops(Module& m, std::vector<PassReport>& reports) {
    // Bound both copied global data and the number of speculative lowers.
    if (m.globals.size() > 256) return;
    unsigned trials = 0, pairs = 0;
    for (auto& f : m.functions) {
        if (trials < 16 && candidate(f)) {
            ++trials;
            const auto before = size(f);
            if (unroll(f, m.globals)) reports.push_back({f.name, "unroll", before, size(f)});
        } else if (pairs < 16 && !f.locals) {
            auto loop = counted(f);
            if (loop.trips < 2) continue;
            ++pairs;
            const auto before = size(f);
            if (pairIterations(f, loop)) reports.push_back({f.name, "unroll-pair", before, size(f)});
        }
        if (trials == 16 && pairs == 16) break;
    }
}

} // namespace advcc::ir
