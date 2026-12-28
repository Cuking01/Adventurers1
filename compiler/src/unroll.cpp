#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "opcodes.hpp"

#include <array>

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

// Record one exact execution path. Never branch on loads, addresses or
// arguments. Nine visits allow a final exit test for an eight-trip loop.
bool trace(const Function& f, Function& out) {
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

// Compare actual code size and register pressure after the remaining O2
// passes. Running this on small private copies leaves the live IR unchanged
// if any check fails. The candidate goes through the normal pipeline once.
bool unroll(Function& f, const std::vector<Word>& globals) {
    Module trial;
    trial.globals = globals;
    auto& g = trial.functions.emplace_back(f.name, f.result);
    g.locals = f.locals;
    g.scalars = f.scalars;
    if (!trace(f, g) || !scalarize(g) || !initialized(g) || !promote(g) || g.locals) return false;
    std::vector<PassReport> scratch;
    simplify(trial, scratch);
    auto cost = [&](const Function& fn) {
        Module m;
        m.globals = globals;
        m.functions.push_back(fn);
        combine(m, scratch);
        hoistInvariants(m.functions[0]);
        const auto p = lower(m);
        return std::pair{p.code.size(), p.functions[0].slots};
    };
    const auto [code, slots] = cost(g);
    const auto [oldCode, oldSlots] = cost(f);
    // Skipping the first loop test can make a compact counted loop tie
    // the straight-line form. Keep the latter if it needs a smaller
    // frame. Neither resource may grow and one must strictly decrease.
    if (code > oldCode || slots > oldSlots || (code == oldCode && slots == oldSlots)) return false;
    f = std::move(g);
    return true;
}
} // namespace

void unrollLocalLoops(Module& m, std::vector<PassReport>& reports) {
    // Bound both copied global data and the number of speculative lowers.
    if (m.globals.size() > 256) return;
    unsigned trials = 0;
    for (auto& f : m.functions) {
        if (!candidate(f)) continue;
        const auto before = size(f);
        if (unroll(f, m.globals)) reports.push_back({f.name, "unroll", before, size(f)});
        if (++trials == 16) break;
    }
}

} // namespace advcc::ir
