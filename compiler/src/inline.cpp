#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"

#include <algorithm>
#include <utility>

namespace advcc::ir {
namespace {

constexpr std::size_t smallBody = 32;
constexpr std::size_t wrapperBody = 48, wrapperGrowth = 44;

struct Body {
    std::vector<Id> order; // reachable blocks, in reverse postorder
    std::size_t references = 0;
    std::size_t callSites = 0;
    bool recursive = false;
    bool eligible = false;
    std::size_t instructions = 0;
    std::size_t work = 0;
    std::size_t returns = 0;
};

// Kosaraju with explicit stacks. Finishing order is also a bottom-up order
// for the acyclic part. Neither direct nor mutual recursion should be unrolled.
std::vector<Id> bottomUp(const Module& m, std::vector<Body>& bodies) {
    const auto n = m.functions.size();
    std::vector<std::vector<Id>> calls(n), callers(n);
    for (Id i = 0; i < n; ++i) {
        auto& body = bodies[i];
        const auto& f = m.functions[i];
        body.order = CFG(f).order;
        for (Id b : body.order) {
            body.instructions += f.blocks[b].code.size() + 1;
            for (Id id : f.blocks[b].code) {
                const Node& node = f.nodes[id];
                if (node.kind == Kind::function) ++bodies[node.data].references;
                if (node.kind == Kind::call || node.kind == Kind::callIndirect || node.kind == Kind::system)
                    ++body.callSites;
                Id target;
                if (node.kind == Kind::call) {
                    target = Id(node.data);
                    ++bodies[target].references;
                } else if (node.kind == Kind::callIndirect &&
                           f.nodes[node.inputs[0]].kind == Kind::function) {
                    // Track a known function pointer for cycle detection only.
                    // An unknown indirect call is always left as a call.
                    target = Id(f.nodes[node.inputs[0]].data);
                } else
                    continue;
                if (target == i) body.recursive = true;
                calls[i].push_back(target);
                callers[target].push_back(i);
            }
        }
    }

    std::vector<Id> order;
    std::vector<bool> seen(n);
    std::vector<std::pair<Id, std::size_t>> dfs;
    for (Id root = 0; root < n; ++root) {
        if (seen[root]) continue;
        seen[root] = true;
        dfs.emplace_back(root, 0);
        while (!dfs.empty()) {
            auto& [here, next] = dfs.back();
            if (next == calls[here].size()) {
                order.push_back(here);
                dfs.pop_back();
                continue;
            }
            Id to = calls[here][next++];
            if (!seen[to]) {
                seen[to] = true;
                dfs.emplace_back(to, 0);
            }
        }
    }

    std::vector<Id> component;
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        if (!seen[*it]) continue;
        component.assign(1, *it);
        seen[*it] = false;
        for (std::size_t i = 0; i < component.size(); ++i) {
            for (Id caller : callers[component[i]]) {
                if (!seen[caller]) continue;
                seen[caller] = false;
                component.push_back(caller);
            }
        }
        if (component.size() > 1)
            for (Id id : component)
                bodies[id].recursive = true;
    }
    return order;
}

// Inlining moves private objects into a contiguous interval of the caller's
// frame. Allow address computations within an object, but not observation of
// its numerical address, passing to a call, storing the address, or carrying
// it through a block parameter. This last restriction avoids a pointer fixpoint.
bool privateStorage(const Function& f, const Body& body) {
    if (!f.locals) return true;
    std::vector<bool> derived(f.nodes.size());
    for (Id b : body.order) {
        for (Id id : f.blocks[b].code) {
            const auto& n = f.nodes[id];
            if (n.kind == Kind::local) derived[id] = true;
            for (std::size_t i = 0; i < n.inputs.size(); ++i) {
                if (!derived[n.inputs[i]]) continue;
                if ((n.kind == Kind::load || n.kind == Kind::store) && !i) continue;
                if (n.kind != Kind::compute || n.type != Type::pointer) return false;
                if (n.op != Op::MOV) {
                    if (n.op != Op::ADD && !(n.op == Op::SUB && !i)) return false;
                    Type offset = f.nodes[n.inputs[1 - i]].type;
                    if (offset != Type::i64 && offset != Type::u64) return false;
                }
                derived[id] = true;
            }
        }
        const auto& t = f.blocks[b].end;
        if (t.value != none && derived[t.value]) return false;
        for (const Edge* e : {&t.yes, &t.no})
            for (Id v : e->arguments)
                if (derived[v]) return false;
    }
    return true;
}

void summarize(const Function& f, Body& body) {
    if (body.recursive || !body.references || f.locals > 32) return;
    const auto limit = body.references == 1 && !f.locals ? wrapperBody : smallBody;
    if (body.instructions > limit) return;
    for (Id b : body.order) {
        const auto& block = f.blocks[b];
        if (block.end.kind == End::ret) ++body.returns;
        body.work += block.parameters.size() + 1;
        body.work += block.end.yes.arguments.size() + block.end.no.arguments.size();
        for (Id id : block.code)
            body.work += 1 + f.nodes[id].inputs.size();
    }
    // Avoid expanding an infinite loop or an unconditional trap into a site
    // with no reachable continuation. Count large calls/phis even if cheap by
    // instruction count alone.
    body.eligible = body.returns && body.work <= 128 && privateStorage(f, body);
}

struct Budget {
    std::size_t growth;
    std::size_t work;

    bool select(const Node& site, const Function& callee, const Body& body, Budget& module) {
        if (!body.eligible || body.work > work || body.work > module.work) return false;
        // A call saves argument moves, CALL/RET and (usually) a result move.
        // Permit larger bodies for a single use, where pruning the original
        // function later can recover almost the full cost.
        const auto overhead = site.inputs.size() + 2 + (callee.result != Type::unit);
        const auto extra = body.instructions > overhead ? body.instructions - overhead : 0;
        if ((body.references != 1 && extra > 8) || extra > growth || extra > module.growth) return false;
        growth -= extra;
        module.growth -= extra;
        work -= body.work;
        module.work -= body.work;
        return true;
    }
};

struct Clone {
    // Scratch mappings grow only to the largest callee. Every lookup refers
    // to a definition visited in this clone, even if node IDs contain holes.
    std::vector<Id> blocks, values;

    void remap(std::vector<Id>& args) const {
        for (Id& arg : args)
            arg = values[arg];
    }

    Id expand(Function& f, Id at, Id site, const Function& callee, const Body& body) {
        if (blocks.size() < callee.blocks.size()) blocks.resize(callee.blocks.size());
        if (values.size() < callee.nodes.size()) values.resize(callee.nodes.size());
        const auto& params = callee.blocks.front().parameters;
        for (std::size_t i = 0; i < params.size(); ++i)
            values[params[i]] = f.nodes[site].inputs[i];

        Index base = f.locals;
        for (Index offset : callee.scalars)
            f.scalars.push_back(base + offset);
        f.locals += callee.locals;

        // The callee cannot branch back to its entry. Splice it directly into
        // the current block. Other blocks preserve their original parameters.
        for (Id b : body.order) {
            const Id dest = blocks[b] = b ? f.addBlock() : at;
            const Block& source = callee.blocks[b];
            if (b)
                for (Id p : source.parameters)
                    values[p] = f.parameter(dest, callee.nodes[p].type);
            for (Id id : source.code) {
                Node copy = callee.nodes[id];
                remap(copy.inputs);
                if (copy.kind == Kind::local) copy.data += base;
                values[id] = f.emit(dest, std::move(copy));
            }
        }

        // Keep the old call ID as the result definition. This also handles
        // existing uses on backedges and in successor blocks. With one return
        // a simple copy suffices; the next GVN pass coalesces it.
        Id continuation = none;
        const bool result = callee.result != Type::unit;
        if (body.returns > 1) {
            continuation = f.addBlock();
            if (result) {
                f.nodes[site] = {Kind::parameter, callee.result};
                f.blocks[continuation].parameters.push_back(site);
            }
        }
        for (Id b : body.order) {
            Block& dest = f.blocks[blocks[b]];
            auto end = callee.blocks[b].end;
            if (end.value != none) end.value = values[end.value];
            if (end.kind == End::ret) {
                if (body.returns == 1) {
                    continuation = blocks[b];
                    if (result) {
                        f.nodes[site] = {Kind::compute, callee.result, 0, {end.value}, Op::MOV};
                        dest.code.push_back(site);
                    }
                } else {
                    dest.end = {End::jump, none, {continuation}};
                    if (result) dest.end.yes.arguments.push_back(end.value);
                }
                continue;
            }
            for (Edge* e : {&end.yes, &end.no}) {
                if (e->block == none) continue;
                e->block = blocks[e->block];
                remap(e->arguments);
            }
            dest.end = std::move(end);
        }
        return continuation;
    }
};
} // namespace

void inlineCalls(Module& m, std::vector<PassReport>& reports) {
    std::vector<Body> bodies(m.functions.size());
    auto order = bottomUp(m, bodies);
    std::size_t total = 0;
    for (const Body& body : bodies)
        total += body.instructions;
    Budget module{std::clamp<std::size_t>(total / 2, 128, 3072),
                  std::clamp<std::size_t>(total * 2, 256, 32768)};
    Clone clone;
    for (Id i : order) {
        auto& f = m.functions[i];
        Body& info = bodies[i];
        // A short wrapper can expose e.g. the captured values of a closure.
        // Keep the usual size limits if another call could inherit a much
        // larger caller frame from the temporary values of this callee.
        const bool wrapper = info.callSites == 1 && info.instructions <= 16 && !info.recursive;
        Budget budget{std::clamp<std::size_t>(info.instructions / 2, wrapper ? wrapperGrowth : 32, 256),
                      std::clamp<std::size_t>(info.instructions * 3, 128, 1024)};
        const auto originalLocals = f.locals;
        bool changed = false;
        // Visit only the original sites. Newly cloned calls were already
        // considered in their own callee's pass. Rebuild each block once to
        // avoid quadratic splitting on a long chain of adjacent calls.
        for (Id b : info.order) {
            auto code = std::move(f.blocks[b].code);
            auto end = std::move(f.blocks[b].end);
            f.blocks[b].code.clear();
            f.blocks[b].end = {};
            Id current = b;
            for (Id id : code) {
                const auto& n = f.nodes[id];
                if (n.kind == Kind::call) {
                    const Id target = Id(n.data);
                    const auto& callee = m.functions[target];
                    const auto& body = bodies[target];
                    if ((wrapper || body.instructions <= smallBody) &&
                        callee.locals <= 64 - (f.locals - originalLocals) &&
                        callee.locals <= none - f.locals && budget.select(n, callee, body, module)) {
                        current = clone.expand(f, current, id, callee, body);
                        changed = true;
                        continue;
                    }
                }
                f.blocks[current].code.push_back(id);
            }
            f.blocks[current].end = std::move(end);
        }
        if (changed) {
            auto before = info.instructions;
            info.instructions = size(f);
            info.order = CFG(f).order;
            reports.push_back({f.name, "inline", before, info.instructions});
        }
        summarize(f, info);
    }
}

} // namespace advcc::ir
