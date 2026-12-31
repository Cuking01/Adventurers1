#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "closed.hpp"
#include "opcodes.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace advcc::ir {
namespace {

constexpr std::size_t smallBody = 32;
constexpr std::size_t wrapperBody = 48, wrapperGrowth = 44;

// Propagate symbols, not numerical pointer bits. A value starts with no
// information, may acquire one target and finally become ambiguous. MOV
// preserves bits even across an integer round trip. Merge both SEL arms and
// all reachable block arguments, including loop-carried ones.
struct Target {
    Id function = none;
    bool ambiguous = false;
};

std::vector<Target> targets(const Function& f, const std::vector<Id>& order) {
    std::vector<Target> facts(f.nodes.size());
    std::vector<std::vector<Id>> users(f.nodes.size());
    std::vector<Id> pending;
    for (Id b : order) {
        const auto& block = f.blocks[b];
        for (Id id : block.code) {
            const auto& n = f.nodes[id];
            if (n.kind == Kind::compute && (n.op == Op::MOV || n.op == Op::SEL)) {
                for (std::size_t i = n.op == Op::SEL ? 1 : 0; i < n.inputs.size(); ++i)
                    users[n.inputs[i]].push_back(id);
                continue;
            }
            facts[id] = n.kind == Kind::function ? Target{Id(n.data)} : Target{none, true};
            pending.push_back(id);
        }
        for (const Edge* edge : {&block.end.yes, &block.end.no}) {
            if (edge->block == none) continue;
            const auto& params = f.blocks[edge->block].parameters;
            for (std::size_t i = 0; i < params.size(); ++i)
                users[edge->arguments[i]].push_back(params[i]);
        }
    }
    for (Id p : f.blocks.front().parameters) {
        facts[p] = {none, true};
        pending.push_back(p);
    }
    while (!pending.empty()) {
        Id from = pending.back();
        pending.pop_back();
        for (Id to : users[from]) {
            auto& fact = facts[to];
            if (fact.ambiguous || (!facts[from].ambiguous && fact.function == facts[from].function)) continue;
            fact = fact.function == none ? facts[from] : Target{none, true};
            pending.push_back(to);
        }
    }
    return facts;
}

bool matches(const Function& f, const Node& call, const Function& callee) {
    const auto& params = callee.blocks.front().parameters;
    if (call.type != callee.result || call.inputs.size() != params.size() + 1) return false;
    for (std::size_t i = 0; i < params.size(); ++i)
        if (f.nodes[call.inputs[i + 1]].type != callee.nodes[params[i]].type) return false;
    return true;
}

using Sites = std::vector<std::vector<bool>>;

bool hasCallbacks(const Function& f) {
    return std::ranges::find(f.nodes, Kind::callIndirect, &Node::kind) != f.nodes.end() &&
           std::ranges::find(f.nodes, Kind::function, &Node::kind) != f.nodes.end();
}

bool mayDispatch(const Module& m) {
    return std::ranges::any_of(m.functions, [](const Function& f) {
        return std::ranges::find(f.nodes, Kind::callIndirect, &Node::kind) != f.nodes.end();
    });
}

bool resolve(Module& m, std::vector<PassReport>& reports, Sites* sites = nullptr) {
    bool resolved = false;
    for (Id i = 0; i < m.functions.size(); ++i) {
        auto& f = m.functions[i];
        if (!hasCallbacks(f)) continue;
        // Expose callbacks written and read in the same block. A global
        // initializer alone is never proof of a mutable cell's contents.
        if (std::ranges::any_of(
                f.nodes, [](const Node& n) { return n.kind == Kind::load && n.type == Type::pointer; })) {
            const auto before = size(f);
            if (simplifyMemory(f)) reports.push_back({f.name, "memory", before, size(f)});
        }
        const auto order = reachableOrder(f);
        const auto facts = targets(f, order);
        bool changed = false;
        for (Id b : order) {
            for (Id id : f.blocks[b].code) {
                auto& n = f.nodes[id];
                if (n.kind != Kind::callIndirect) continue;
                const auto target = facts[n.inputs.front()].function;
                // CALLR only checks that the pointer is in range. A raw
                // mismatched ABI must not become an invalid direct call.
                if (target == none || !matches(f, n, m.functions[target])) continue;
                n.kind = Kind::call;
                n.data = target;
                n.inputs.erase(n.inputs.begin());
                changed = true;
                if (sites) {
                    if (sites->empty()) sites->resize(m.functions.size());
                    auto& touched = (*sites)[i];
                    if (touched.empty()) touched.resize(f.nodes.size());
                    touched[id] = true;
                }
            }
        }
        if (changed) {
            resolved = true;
            const auto count = size(f);
            reports.push_back({f.name, "direct", count, count});
        }
    }
    return resolved;
}

// A conditional expression may forward the result via a shared return
// block. In the late pass, also follow bit-preserving MOVs. Conversions
// like F2I, cleanups and destructors must still run after the call.
bool returned(const Function& f, const Block& block, std::size_t pos, bool copies) {
    const bool result = f.result != Type::unit;
    Id value = block.code[pos];
    for (++pos; pos < block.code.size(); ++pos) {
        const auto& n = f.nodes[block.code[pos]];
        if (!copies || !result || n.kind != Kind::compute || n.op != Op::MOV || n.inputs[0] != value)
            return false;
        value = block.code[pos];
    }
    const auto& t = block.end;
    if (t.kind == End::ret) return t.value == (result ? value : none);
    if (t.kind != End::jump) return false;
    const auto& out = f.blocks[t.yes.block];
    if (out.end.kind != End::ret || !out.code.empty()) return false;
    if (!result) return out.parameters.empty();
    return out.parameters.size() == 1 && out.end.value == out.parameters.front() &&
           t.yes.arguments.front() == value;
}

// Keep the later recognition deliberately narrow. In particular, a SYS
// may inspect memory, and an arbitrary load may observe a stack address.
bool safeValue(const Function& f, const Node& n) {
    switch (n.kind) {
    case Kind::constant:
    case Kind::global:
    case Kind::function:
        return true;
    case Kind::compute:
        return !mayFault(n.op);
    case Kind::load:
        return f.nodes[n.inputs.front()].kind == Kind::global;
    default:
        return false;
    }
}

// A previously opaque callback may now be a direct arithmetic leaf.
// Bound inspection at each site and never follow another call edge.
bool simpleLeaf(const Function& f, bool allowIndirectReads = false) {
    const auto& entry = f.blocks.front();
    if (f.locals || entry.end.kind != End::ret || entry.code.size() > smallBody) return false;
    return std::ranges::all_of(entry.code, [&](Id id) {
        const auto& n = f.nodes[id];
        return (allowIndirectReads && n.kind == Kind::load) || safeValue(f, n);
    });
}

void eliminateTailRecursion(Module& m, Id index, std::vector<PassReport>& reports, bool retry) {
    auto& f = m.functions[index];
    // No frame object can outlive an iteration. Require at least one
    // genuine non-recursive return and no unaccounted-for calls.
    if (f.locals || f.blocks.front().parameters.size() > 64) return;
    if (std::ranges::none_of(f.nodes, [&](const Node& n) { return n.kind == Kind::call && n.data == index; }))
        return;
    CFG cfg(f);
    std::vector<Id> tails(f.blocks.size(), none);
    bool recursive = false;
    std::size_t before = 0;
    for (Id b : cfg.order) {
        const auto& block = f.blocks[b];
        before += block.code.size() + 1;
        if (retry && block.end.kind == End::trap) return;
        for (std::size_t pos = 0; pos < block.code.size(); ++pos) {
            const auto& n = f.nodes[block.code[pos]];
            if (n.kind == Kind::call && n.data == index) {
                if (!returned(f, block, pos, retry)) return;
                tails[b] = Id(pos);
                recursive = true;
            } else if (n.kind == Kind::call) {
                if (!retry || !simpleLeaf(m.functions[n.data])) return;
            } else if (n.kind == Kind::callIndirect || (retry && !safeValue(f, n))) {
                return;
            }
        }
    }
    if (!recursive) return;
    auto baseCase = [&](Id b) {
        return tails[b] == none && f.blocks[b].end.kind == End::ret &&
               std::ranges::any_of(cfg.predecessors[b], [&](Id p) { return tails[p] == none; });
    };
    if (std::ranges::none_of(cfg.order, baseCase)) return;

    // Move the old entry and its parameters together. All existing uses
    // keep their SSA IDs. Only the fresh entry is subject to the call ABI.
    Id header = f.addBlock();
    std::swap(f.blocks[0], f.blocks[header]);
    for (Id p : f.blocks[header].parameters)
        f.parameter(0, f.nodes[p].type);
    f.jump(0, header, f.blocks[0].parameters);
    for (Id b : cfg.order) {
        if (tails[b] == none) continue;
        auto& block = f.blocks[b ? b : header];
        auto& call = f.nodes[block.code[tails[b]]];
        block.code.resize(tails[b]);
        block.end = {End::jump, none, {header, std::move(call.inputs)}};
    }
    reports.push_back({f.name, "tail", before, size(f)});
}

void tailCalls(Module& m, std::vector<PassReport>& reports, bool retry = false) {
    for (Id i = 0; i < m.functions.size(); ++i)
        eliminateTailRecursion(m, i, reports, retry);
}

struct Body {
    std::vector<Id> order; // reachable blocks, in reverse postorder
    std::size_t references = 0;
    std::size_t callSites = 0;
    bool leaf = true;
    bool recursive = false;
    bool eligible = false;
    bool conditional = false;
    std::size_t instructions = 0;
    std::size_t work = 0;
    std::size_t returns = 0;
    bool retained = false;
    std::size_t immediates = 0;
};

// Kosaraju with explicit stacks. Finishing order is also a bottom-up order
// for the acyclic part. Neither direct nor mutual recursion should be unrolled.
std::vector<Id> bottomUp(const Module& m, std::vector<Body>& bodies) {
    const auto n = m.functions.size();
    std::vector<std::vector<Id>> calls(n), callers(n);
    for (Id i = 0; i < n; ++i) {
        auto& body = bodies[i];
        const auto& f = m.functions[i];
        body.order = reachableOrder(f);
        for (Id b : body.order) {
            body.instructions += f.blocks[b].code.size() + 1;
            for (Id id : f.blocks[b].code) {
                const Node& node = f.nodes[id];
                if (node.kind == Kind::function) ++bodies[node.data].references;
                if (node.kind == Kind::call || node.kind == Kind::callIndirect || node.kind == Kind::system)
                    ++body.callSites;
                if (node.kind == Kind::call || node.kind == Kind::callIndirect) body.leaf = false;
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

void summarize(const Function& f, Body& body, bool late = false) {
    if (body.recursive || !body.references || f.locals > 32) return;
    const auto limit = (body.references == 1 || late) && !f.locals ? wrapperBody : smallBody;
    if (body.instructions > limit) return;
    for (Id b : body.order) {
        const auto& block = f.blocks[b];
        if (block.end.kind == End::ret) ++body.returns;
        body.work += block.parameters.size() + 1;
        body.work += block.end.yes.arguments.size() + block.end.no.arguments.size();
        for (Id id : block.code) {
            body.work += 1 + f.nodes[id].inputs.size();
            const auto& n = f.nodes[id];
            if (n.kind == Kind::constant || n.kind == Kind::function || n.kind == Kind::global)
                ++body.immediates;
        }
    }
    // Avoid expanding an infinite loop or an unconditional trap into a site
    // with no reachable continuation. Count large calls/phis even if cheap by
    // instruction count alone.
    body.eligible = body.returns && body.work <= 128 && privateStorage(f, body);
}

// A literal size or tag can select one short path through an otherwise
// expensive helper. Estimate only. The clone keeps all blocks, checks and
// effects until the ordinary simplifier proves which ones it can remove.
bool shortPath(const Function& caller, const Node& site, const Function& f, std::size_t limit) {
    constexpr std::size_t maxNodes = 256, maxBlocks = 16;
    if (f.nodes.size() > maxNodes || f.blocks.size() > maxNodes) return false;
    std::array<std::optional<Word>, maxNodes> values;
    std::array<Index, maxNodes> frameExtent{};
    bool local = false, literal = false;
    const auto& args = f.blocks.front().parameters;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto& n = caller.nodes[site.inputs[i]];
        if (n.kind == Kind::local) {
            frameExtent[args[i]] = caller.locals - Index(n.data);
            local = true;
        }
        if (n.kind == Kind::constant) {
            values[args[i]] = n.data;
            literal = true;
        }
    }
    if (!local || !literal) return false;
    std::array<bool, maxNodes> visited{};
    std::size_t cost = 0;
    Id b = 0;
    for (std::size_t step = 0; step < maxBlocks; ++step) {
        if (visited[b]) return false;
        visited[b] = true;
        const auto& block = f.blocks[b];
        for (Id id : block.code) {
            const auto& n = f.nodes[id];
            if (n.kind == Kind::constant) {
                values[id] = n.data;
                continue;
            }
            if (n.kind == Kind::global || n.kind == Kind::function) continue;
            if (n.kind == Kind::compute && n.inputs.size() == 2) {
                using enum Op;
                Id x = n.inputs[0], y = n.inputs[1];
                if (values[x] && values[y] &&
                    (n.op == EQ || n.op == NE || n.op == ULT || n.op == ULE || n.op == SLT || n.op == SLE)) {
                    values[id] = adventure::vm::evaluate(n.op, *values[x], *values[y]);
                    continue;
                }
                // Fixed addresses in the caller's frame need no ADD.
                if (n.op == ADD && n.type == Type::pointer && values[y] && *values[y] < frameExtent[x])
                    continue;
            }
            if (++cost > limit) return false;
        }
        const auto& end = block.end;
        if (end.kind == End::ret) return true;
        if (end.kind != End::branch && end.kind != End::jump) return false;
        if (end.kind == End::branch && !values[end.value]) return false;
        const auto& edge = end.kind == End::jump || *values[end.value] ? end.yes : end.no;
        b = edge.block;
        if (visited[b]) return false;
        const auto& params = f.blocks[b].parameters;
        for (std::size_t i = 0; i < params.size(); ++i)
            values[params[i]] = values[edge.arguments[i]];
    }
    return false;
}

struct Budget {
    std::size_t growth;
    std::size_t work;
    Index locals = 64;

    bool select(const Function& caller, const Node& site, const Function& callee, const Body& body,
                Budget& module, bool leafOnly, bool indirect) {
        if ((!body.eligible && !body.conditional) || body.work > work || body.work > module.work ||
            callee.locals > locals)
            return false;
        // A call saves argument moves, CALL/RET and (usually) a result move.
        // Permit larger bodies for a single use, where pruning the original
        // function later can recover almost the full cost.
        const auto overhead = site.inputs.size() + 2 + (callee.result != Type::unit);
        auto extra = body.instructions > overhead ? body.instructions - overhead : 0;
        if (!body.eligible) {
            // Reserve the maximum predicted growth. Both work limits still
            // pay for the entire body, including untaken arms.
            if (!shortPath(caller, site, callee, overhead + 3)) return false;
            extra = 3;
        }
        // A function table keeps the original body even for a single
        // call. Limit newly exposed sites to the call cost, excluding
        // immediates. Allow one receiver adjustment, or three operations
        // for a forwarding wrapper that also unpacks a member pointer.
        if (body.retained && indirect) {
            auto allowance = body.immediates;
            if (!site.inputs.empty() &&
                callee.nodes[callee.blocks[0].parameters.front()].type == Type::pointer)
                allowance += body.callSites == 1 ? 3 : 1;
            if (extra > allowance) return false;
        }
        if ((body.references != 1 && extra > (leafOnly ? 0u : 8u)) || extra > growth || extra > module.growth)
            return false;
        // A simple callback may read a reference to the caller's current
        // record. Clone loads in place, keeping address checks and order.
        if (leafOnly && !simpleLeaf(callee, true)) return false;
        growth -= extra;
        module.growth -= extra;
        work -= body.work;
        module.work -= body.work;
        locals -= callee.locals;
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

// Recompute the call graph for newly resolved callbacks, but charge both
// rounds to the original per-function and whole-module expansion budgets.
struct Inliner {
    Budget module{};
    std::vector<Id>* leafCallers = nullptr;
    std::span<const Index> retained{};
    Sites resolved{};
    std::vector<Budget> budgets;
    void run(Module& m, std::vector<PassReport>& reports, const Sites* sites = nullptr,
             const Compilation* closed = nullptr);
};

void Inliner::run(Module& m, std::vector<PassReport>& reports, const Sites* sites,
                  const Compilation* closed) {
    std::vector<Body> bodies(m.functions.size());
    auto order = bottomUp(m, bodies);
    for (auto i : retained) {
        auto j = functionNumber(m.globals.at(i));
        if (j && j <= m.functions.size()) bodies[j - 1].retained = true;
    }
    if (leafCallers) {
        // Small bodies exposed by scalarization or range folding get a
        // single, bounded opportunity. Never grow a caller's local area.
        module = {256, 4096, 0};
        budgets.assign(bodies.size(), Budget{32, 256, 0});
    } else if (!sites) {
        std::size_t total = 0;
        for (const Body& body : bodies)
            total += body.instructions;
        // A single-use wrapper often disappears once its caller is
        // simplified. Allow up to one copy of the live IR across the whole
        // module, still bounded by both absolute and per-caller limits.
        module = {std::clamp<std::size_t>(total, 128, 3072), std::clamp<std::size_t>(total * 4, 256, 32768)};
        budgets.resize(bodies.size());
    } else if (closed) {
        // Ordinary budgets expired before pruning and renumbering. Give
        // newly resolved leaf callbacks a smaller, separate allowance.
        module = {32, 1024, 0};
        budgets.assign(bodies.size(), Budget{8, 128, 0});
        // A retained callback cannot recover its body size from pruning.
        ++bodies[m.entry].references;
        if (closed->initializer != none) ++bodies[closed->initializer].references;
        for (Index cell : closed->functionCells)
            if (Word address = m.globals[cell]) ++bodies[functionNumber(address) - 1].references;
    }
    Clone clone;
    for (Id i : order) {
        auto& f = m.functions[i];
        Body& info = bodies[i];
        // A short wrapper can expose e.g. the captured values of a closure.
        // Keep the usual size limits if another call could inherit a much
        // larger caller frame from the temporary values of this callee.
        const bool wrapper = info.callSites == 1 && info.instructions <= 16 && !info.recursive;
        auto& budget = budgets[i];
        if (!sites && !leafCallers)
            budget = {std::clamp<std::size_t>(info.instructions / 2, wrapper ? wrapperGrowth : 32, 256),
                      std::clamp<std::size_t>(info.instructions * 3, 128, 1024)};
        else if (sites && (*sites)[i].empty()) {
            summarize(f, info);
            continue;
        }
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
                if (n.kind == Kind::call && (!sites || (*sites)[i][id])) {
                    const Id target = Id(n.data);
                    bool indirect =
                        sites || (!resolved.empty() && id < resolved[i].size() && resolved[i][id]);
                    const auto& callee = m.functions[target];
                    const auto& body = bodies[target];
                    if ((wrapper || body.conditional || body.instructions <= smallBody) &&
                        callee.locals <= none - f.locals &&
                        budget.select(f, n, callee, body, module, closed != nullptr, indirect)) {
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
            info.order = reachableOrder(f);
            info.instructions = info.order.size();
            for (Id block : info.order)
                info.instructions += f.blocks[block].code.size();
            if (leafCallers) leafCallers->push_back(i);
            const char* pass = leafCallers ? "leaf-inline" : closed ? "callback-inline" : "inline";
            reports.push_back({f.name, pass, before, info.instructions});
        }
        summarize(f, info, leafCallers != nullptr);
        if (leafCallers) {
            // Count parameter moves, CALL/RET and a possible result move.
            // Constants can usually be encoded as VM operands. A SYS stays
            // in place with its original buffer and effects. A direct or
            // indirect callee disqualifies the body even after expansion.
            const auto overhead = f.blocks[0].parameters.size() + 2 + (f.result != Type::unit);
            // A single straight-line leaf often exposes an address, a
            // load and an initialization store that disappear together
            // in its caller. Charge the entire clone to both budgets.
            const bool access = info.eligible && info.order.size() == 1 &&
                                std::ranges::any_of(f.blocks.front().code, [&](Id id) {
                                    const auto kind = f.nodes[id].kind;
                                    return kind == Kind::load || kind == Kind::store;
                                });
            const auto allowance = access ? 3u : 0u;
            info.conditional = info.eligible && !info.callSites && !f.locals && info.order.size() > 1;
            info.eligible &= info.leaf && !f.locals && info.order.size() <= 4 &&
                             info.instructions <= overhead + info.immediates + allowance;
        }
    }
}
} // namespace

void detail::optimizeSpecializedCalls(Compilation& result, bool callbacks) {
    auto& m = result.module;
    Sites sites;
    if (callbacks) resolve(m, result.passes, &sites);
    // Drop unused function symbols before counting remaining references.
    verify(m);
    simplify(m, result.passes);
    verify(m);
    if (sites.empty()) return;
    const auto start = result.passes.size();
    Inliner{}.run(m, result.passes, &sites, &result);
    if (result.passes.size() != start) {
        simplify(m, result.passes);
        verify(m);
    }
}

void detail::retryTailCalls(Module& m, std::vector<PassReport>& reports) {
    const auto start = reports.size();
    tailCalls(m, reports, true);
    if (reports.size() != start) {
        simplify(m, reports);
        verify(m);
    }
}

std::vector<Id> detail::inlineSmallLeaves(Module& m, std::vector<PassReport>& reports,
                                          std::span<const Index> cells) {
    if (m.functions.size() < 2) return {};
    std::vector<Id> callers;
    Inliner pass;
    pass.leafCallers = &callers;
    pass.retained = cells;
    pass.run(m, reports);
    return callers;
}

void inlineCalls(Module& m, std::vector<PassReport>& reports) {
    Inliner{}.run(m, reports);
}

void optimizeCalls(Module& m, std::vector<PassReport>& reports) {
    detail::optimizeCalls(m, reports, {});
}

void detail::optimizeCalls(Module& m, std::vector<PassReport>& reports, std::span<const Index> cells) {
    if (!cells.empty() && mayDispatch(m) && foldDispatch(m, cells, reports)) simplify(m, reports);
    // Remove orphaned function addresses before computing reference counts.
    Inliner pass;
    pass.retained = cells;
    if (resolve(m, reports, cells.empty() ? nullptr : &pass.resolved)) simplify(m, reports);
    tailCalls(m, reports);
    const auto start = reports.size();
    pass.run(m, reports);
    if (reports.size() == start) return;
    if (cells.empty() ? std::ranges::none_of(m.functions, hasCallbacks) : !mayDispatch(m)) return;

    // Inlining apply(callback, ...) can expose a callback in the caller.
    // A constant argument may also select just one branch of a dispatcher.
    // Retry only newly-direct sites, without iterative unrolling.
    simplify(m, reports);
    if (foldDispatch(m, cells, reports)) simplify(m, reports);
    Sites sites;
    if (resolve(m, reports, &sites)) {
        simplify(m, reports);
        tailCalls(m, reports);
        pass.run(m, reports, &sites);
    }
}

} // namespace advcc::ir
