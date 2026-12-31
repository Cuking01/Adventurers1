#include "advcc/optimize.hpp"
#include "predicate.hpp"

#include <algorithm>
#include <optional>

namespace advcc::ir {
namespace {

// A first-discovery order puts every dominator before its uses. This pass
// doesn't need to construct a dominator tree or a full predecessor list.
void refreshOrder(Function& f, std::vector<Id>& previous) {
    std::vector<Id> order{0};
    std::vector<bool> seen(f.blocks.size());
    seen[0] = true;
    for (std::size_t i = 0; i < order.size(); ++i) {
        const auto& end = f.blocks[order[i]].end;
        for (Id to : {end.yes.block, end.no.block}) {
            if (to == none || seen[to]) continue;
            seen[to] = true;
            order.push_back(to);
        }
    }
    // Remove newly dead terminators as well as instructions. Otherwise
    // dumps can retain references to values subsequently folded away.
    for (Id b : previous)
        if (!seen[b]) f.blocks[b] = {};
    previous = std::move(order);
}

bool comparisonOnly(const Function& f, const Block& block) {
    if (block.code.size() != 1 || block.code.front() != block.end.value) return false;
    const auto& test = f.nodes[block.end.value];
    return test.kind == Kind::compute && inverseComparison(test.op) != Op::NOP;
}

// The preceding branch may have proved this comparison on one edge, even
// when neither operand is a constant. Match SSA values after parallel copies.
std::optional<bool> compareAfter(const Node& branch, bool taken, Op op, Id x, Id y) {
    if (branch.kind != Kind::compute || (branch.op != op && branch.op != inverseComparison(op)))
        return {};
    const bool same = branch.inputs[0] == x && branch.inputs[1] == y;
    const bool reversed = branch.inputs[0] == y && branch.inputs[1] == x;
    if (op == Op::EQ || op == Op::NE) {
        if (!same && !reversed) return {};
    } else if (branch.op == op ? !same : !reversed) return {};
    return taken == (branch.op == op);
}

// On one incoming edge, a rejected candidate can have a known score of
// zero. It cannot beat any unsigned best score, even a loop-carried one.
std::optional<bool> compareOnEdge(const Function& f, Op op, Id x, Id y) {
    using enum Op;
    if (x == y) return op == EQ || op == ULE || op == SLE;
    const bool a = f.nodes[x].kind == Kind::constant;
    const bool b = f.nodes[y].kind == Kind::constant;
    if (!a && !b) return {};
    const Word sign = (op == SLT || op == SLE) ? Word(1) << 63 : 0;
    const Word left = f.nodes[x].data ^ sign, right = f.nodes[y].data ^ sign;
    if (a && b) {
        if (op == EQ || op == NE) return (left == right) == (op == EQ);
        return op == ULT || op == SLT ? left < right : left <= right;
    }
    if ((op == ULT || op == SLT) && ((a && left == ~Word{}) || (b && !right))) return false;
    if ((op == ULE || op == SLE) && ((a && !left) || (b && right == ~Word{}))) return true;
    return {};
}

bool bypassForwarders(Function& f, std::vector<Id>& order) {
    enum State : unsigned char { keep, candidate, active, forward, test };
    std::vector<State> state(f.blocks.size(), keep);
    std::vector<Id> owner(f.nodes.size(), none);
    bool hasTest = false;
    for (Id b : order) {
        const auto& block = f.blocks[b];
        if (!b) continue;
        if (block.code.empty() && block.end.kind == End::jump && block.end.yes.block != b)
            state[b] = candidate;
        else if (block.end.kind == End::branch && (block.code.empty() || comparisonOnly(f, block))) {
            state[b] = test;
            hasTest = true;
            if (!block.code.empty()) owner[block.end.value] = b;
        } else
            continue;
        for (Id p : block.parameters)
            owner[p] = b;
    }
    // A parameter used by a dominated block must still be defined here.
    // A comparison can be eliminated on an edge only if nothing else
    // needs its result, including this block's own outgoing arguments.
    for (Id b : order) {
        auto use = [&](Id id, bool condition = false) {
            if (id == none || owner[id] == none) return;
            if (owner[id] != b || (!condition && f.nodes[id].kind != Kind::parameter))
                state[owner[id]] = keep;
        };
        const auto& block = f.blocks[b];
        for (Id id : block.code)
            for (Id input : f.nodes[id].inputs)
                use(input);
        use(block.end.value, true);
        for (auto edge : {&block.end.yes, &block.end.no})
            for (Id arg : edge->arguments)
                use(arg);
    }

    // Outgoing arguments are parallel copies. Resolve every parameter
    // against the unmodified incoming edge, even for a backedge permutation.
    auto resolve = [&](const Edge& e, Id id) {
        return owner[id] == e.block ? e.arguments[f.nodes[id].data] : id;
    };
    auto redirect = [&](Edge& e, Edge result) {
        for (Id& arg : result.arguments)
            arg = resolve(e, arg);
        e = std::move(result);
    };
    auto bypass = [&](Edge& e) {
        if (e.block != none && state[e.block] == forward) redirect(e, f.blocks[e.block].end.yes);
    };
    std::vector<Id> path;
    for (Id b : order) {
        while (state[b] == candidate) {
            state[b] = active;
            path.push_back(b);
            b = f.blocks[b].end.yes.block;
        }
        // Keep one anchor in a jump-only cycle. Unwind the rest into a
        // single self-edge, including its complete argument permutation.
        if (state[b] == active) state[b] = keep;
        while (!path.empty()) {
            Id id = path.back();
            path.pop_back();
            auto& block = f.blocks[id];
            bypass(block.end.yes);
            if (state[id] == keep) continue;
            // Bound growth per incoming edge. A wide join after a long
            // chain of narrow jumps must not cost width * chain length.
            state[id] = block.end.yes.arguments.size() <= block.parameters.size() + 8 ? forward : keep;
        }
    }
    for (Id b : order) {
        if (state[b] == forward) continue;
        bypass(f.blocks[b].end.yes);
        bypass(f.blocks[b].end.no);
    }
    const auto removed = std::erase_if(order, [&](Id b) {
        if (state[b] != forward) return false;
        f.blocks[b] = {};
        return true;
    });
    if (!hasTest) return removed != 0;

    // Short-circuit or compare on a known incoming value. Other edges
    // still evaluate the original test, including any prior side effects.
    // Visit successors first where possible, without chasing cycles.
    bool threaded = false;
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        auto& end = f.blocks[*it].end;
        for (Edge* e : {&end.yes, &end.no}) {
            if (e->block == none || e->block == *it || state[e->block] != test) continue;
            const auto& next = f.blocks[e->block].end;
            bool taken;
            if (f.blocks[e->block].code.empty()) {
                const Id condition = resolve(*e, next.value);
                if (end.kind == End::branch && condition == end.value)
                    taken = e == &end.yes;
                else if (f.nodes[condition].kind == Kind::constant)
                    taken = f.nodes[condition].data != 0;
                else
                    continue;
            } else {
                const auto& cmp = f.nodes[next.value];
                const auto x = resolve(*e, cmp.inputs[0]), y = resolve(*e, cmp.inputs[1]);
                auto result = compareOnEdge(f, cmp.op, x, y);
                if (!result && end.kind == End::branch)
                    result = compareAfter(f.nodes[end.value], e == &end.yes, cmp.op, x, y);
                if (!result) continue;
                taken = *result;
            }
            const auto& out = taken ? next.yes : next.no;
            if (out.block == e->block || out.arguments.size() > e->arguments.size() + 8) continue;
            redirect(*e, out);
            threaded = true;
        }
    }
    // Threading can make whole subgraphs unreachable and expose new
    // dominators. Refresh both the block set and the order for mergeChains.
    if (threaded) refreshOrder(f, order);
    return threaded || removed != 0;
}

// A checked query often loads its result on one arm and then tests the
// same status again at the join. The join parameters may be used directly
// by the return blocks, which prevents ordinary forwarding. Redirect the
// short arm only when its destination has no other entrances or exits.
// Leave the other arm's computation (including any faulting load) intact.
bool threadReturn(Function& f, Terminator& end, bool taken, std::vector<std::size_t>& incoming,
                  std::vector<Id>& alias) {
    auto& direct = taken ? end.yes : end.no;
    Id join = direct.block, via = taken ? end.no.block : end.yes.block;
    if (!join || !via || incoming[join] != 2 || incoming[via] != 1) return false;
    auto& test = f.blocks[join];
    const auto& path = f.blocks[via].end;
    if (!test.code.empty() || test.end.kind != End::branch || test.end.value != end.value ||
        path.kind != End::jump || path.yes.block != join)
        return false;
    auto& out = taken ? test.end.yes : test.end.no;
    if (!out.block || incoming[out.block] != 1) return false;
    auto& result = f.blocks[out.block];
    if (result.end.kind != End::ret) return false;

    // Resolve against the original incoming copies. The join still
    // dominates every other use of its parameters.
    for (std::size_t i = 0; i < test.parameters.size(); ++i)
        alias[test.parameters[i]] = direct.arguments[i];
    auto replace = [&](Id& id) {
        if (id != none && alias[id] != none) id = alias[id];
    };
    for (Id& arg : out.arguments)
        replace(arg);
    for (Id id : result.code)
        for (Id& input : f.nodes[id].inputs)
            replace(input);
    replace(result.end.value);
    for (Id id : test.parameters)
        alias[id] = none;
    direct = std::move(out);
    test.end = {End::jump, none, std::move(taken ? test.end.no : test.end.yes)};
    --incoming[join];
    return true;
}

bool mergeChains(Function& f, std::vector<Id>& order) {
    bool changed = false;
    std::vector<std::size_t> incoming(f.blocks.size());
    for (Id b : order) {
        auto& end = f.blocks[b].end;
        if (end.kind == End::branch && end.yes.block == end.no.block &&
            end.yes.arguments == end.no.arguments) {
            // Keep all computations, including a potentially faulting condition.
            end = {End::jump, none, std::move(end.yes)};
            changed = true;
        }
        for (Id to : {end.yes.block, end.no.block})
            if (to != none) ++incoming[to];
    }

    // A unique incoming jump dominates its destination. Flatten whole
    // chains from their heads, so no code vector is repeatedly prepended.
    std::vector<Id> alias(f.nodes.size(), none);
    bool threaded = false;
    for (Id b : order) {
        auto& end = f.blocks[b].end;
        if (end.kind == End::branch)
            threaded |= threadReturn(f, end, true, incoming, alias) ||
                        threadReturn(f, end, false, incoming, alias);
    }
    if (threaded) {
        refreshOrder(f, order);
        changed = true;
    }
    auto resolve = [&](Id id) { return id != none && alias[id] != none ? alias[id] : id; };
    for (Id b : order) {
        auto& block = f.blocks[b];
        auto& end = block.end;
        if (end.kind == End::missing) continue; // already merged
        while (end.kind == End::jump && incoming[end.yes.block] == 1) {
            auto& next = f.blocks[end.yes.block];
            for (std::size_t i = 0; i < next.parameters.size(); ++i)
                alias[next.parameters[i]] = resolve(end.yes.arguments[i]);
            block.code.insert(block.code.end(), next.code.begin(), next.code.end());
            end = std::move(next.end);
            next = {};
            changed = true;
        }
        for (Id id : block.code)
            for (Id& input : f.nodes[id].inputs)
                input = resolve(input);
        end.value = resolve(end.value);
        for (auto edge : {&end.yes, &end.no})
            for (Id& arg : edge->arguments)
                arg = resolve(arg);
    }
    return changed;
}

// A returned record is commonly written through a hidden pointer. If
// both terminal arms perform the very same writes in the same order,
// select one value once and retain one copy of the writes. No access
// is speculated, including on a path where the second field can fault.
bool selectStores(Function& f, Id b, const std::vector<std::size_t>& incoming) {
    auto& end = f.blocks[b].end;
    auto terminal = [&](Id id) {
        const auto& arm = f.blocks[id];
        return incoming[id] == 1 && arm.parameters.empty() && arm.end.kind == End::ret &&
               arm.end.value == none;
    };
    if (!terminal(end.yes.block) || !terminal(end.no.block)) return false;
    const auto& yes = f.blocks[end.yes.block].code;
    const auto& no = f.blocks[end.no.block].code;
    if (yes.empty() || yes.size() != no.size() || yes.size() > 8) return false;
    // Each arm may carry its own copy of the field offset literal.
    auto same = [&](Id i, Id j) {
        const auto& a = f.nodes[i];
        const auto& z = f.nodes[j];
        return i == j ||
               (a.kind == Kind::constant && z.kind == Kind::constant && a.type == z.type && a.data == z.data);
    };
    Id x = none, y = none;
    for (std::size_t i = 0; i < yes.size(); ++i) {
        const auto& left = f.nodes[yes[i]];
        const auto& right = f.nodes[no[i]];
        if (left.kind != right.kind) return false;
        if (left.kind == Kind::constant && same(yes[i], no[i])) continue;
        if (left.kind == Kind::compute) {
            if (left.type != Type::pointer || right.type != Type::pointer || left.op != Op::ADD ||
                right.op != Op::ADD || !std::ranges::equal(left.inputs, right.inputs, same))
                return false;
            continue;
        }
        if (left.kind != Kind::store) return false;
        // Either the exact same pointer or the two matching field
        // addresses computed immediately before these stores.
        if (left.inputs[0] != right.inputs[0] &&
            (!i || left.inputs[0] != yes[i - 1] || right.inputs[0] != no[i - 1]))
            return false;
        if (same(left.inputs[1], right.inputs[1])) continue;
        if (x == none) {
            x = left.inputs[1];
            y = right.inputs[1];
        } else if (x != left.inputs[1] || y != right.inputs[1])
            return false;
    }
    // Values from outside either single-entry terminal arm necessarily
    // dominate the original branch.
    if (x == none || f.nodes[x].type != f.nodes[y].type || std::ranges::find(yes, x) != yes.end() ||
        std::ranges::find(no, y) != no.end())
        return false;
    const Id condition = end.value, keep = end.yes.block;
    end = {};
    const Id selected = f.compute(b, Op::SEL, f.nodes[x].type, {condition, x, y});
    for (std::size_t i = 0; i < yes.size(); ++i) {
        auto& n = f.nodes[yes[i]];
        if (n.kind == Kind::store && !same(n.inputs[1], f.nodes[no[i]].inputs[1])) n.inputs[1] = selected;
    }
    f.jump(b, keep);
    return true;
}
} // namespace

bool simplifyCFG(Function& f) {
    if (f.blocks.size() == 1) return false;
    std::vector<Id> order;
    refreshOrder(f, order);
    bool changed = false;
    // Merging can expose identical arms and new forwarding blocks. Bound
    // rounds so deeply nested diamonds cannot require quadratic rescans.
    for (int round = 0; round < 4 && order.size() > 1; ++round) {
        bool progress = bypassForwarders(f, order);
        progress |= mergeChains(f, order);
        if (!progress) break;
        changed = true;
        std::erase_if(order, [&](Id b) { return f.blocks[b].end.kind == End::missing; });
    }
    return changed;
}

// Convert a branch carrying one choice between values already computed
// before it. Never speculate a load, arithmetic, call or side effect from
// either arm. Restrict joins to the two edges being replaced so the
// selected value needs no extra copy at a shared destination.
bool selectValues(Function& f) {
    if (f.blocks.size() == 1) return false;
    std::vector<Id> order;
    refreshOrder(f, order);
    std::vector<std::size_t> incoming(f.blocks.size());
    auto countIncoming = [&] {
        std::ranges::fill(incoming, 0);
        for (Id b : order) {
            const auto& end = f.blocks[b].end;
            for (Id to : {end.yes.block, end.no.block})
                if (to != none) ++incoming[to];
        }
    };
    countIncoming();
    // Literals in a single-entry branch arm are free immediates. Move
    // only those definitions to expose choices such as x ? 4 : 0. Real
    // computations and memory accesses must stay on their original paths.
    bool moved = false;
    for (Id b : order) {
        auto& parent = f.blocks[b];
        if (parent.end.kind != End::branch) continue;
        // Only expose a return pair or a common successor. Bypassing an
        // unrelated literal arm can turn a fall-through into an extra jump.
        const Id yes = parent.end.yes.block, no = parent.end.no.block;
        auto literalArm = [&](Id arm) {
            const auto& child = f.blocks[arm];
            return arm && incoming[arm] == 1 && child.parameters.empty() &&
                   std::ranges::all_of(child.code, [&](Id i) { return f.nodes[i].kind == Kind::constant; });
        };
        auto successor = [&](Id arm) {
            const auto& end = f.blocks[arm].end;
            return end.kind == End::jump && literalArm(arm) ? end.yes.block : arm;
        };
        const bool returns = f.blocks[yes].end.kind == End::ret && f.blocks[no].end.kind == End::ret &&
                             literalArm(yes) && literalArm(no);
        const Id dest = successor(yes);
        if (!returns && (dest != successor(no) || incoming[dest] != 2)) continue;
        for (Id arm : {yes, no}) {
            auto& child = f.blocks[arm];
            if (child.code.empty() || (!returns && arm == dest)) continue;
            parent.code.insert(parent.code.end(), child.code.begin(), child.code.end());
            child.code.clear();
            moved = true;
        }
    }
    if (moved) {
        bypassForwarders(f, order);
        refreshOrder(f, order);
        countIncoming();
    }
    auto result = [&](Id arm) {
        const auto& block = f.blocks[arm];
        if (incoming[arm] != 1 || !block.parameters.empty() || !block.code.empty() ||
            block.end.kind != End::ret)
            return none;
        return block.end.value;
    };
    bool changed = moved;
    for (Id b : order) {
        auto& end = f.blocks[b].end;
        if (end.kind != End::branch) continue;
        const Id condition = end.value;
        auto choose = [&](Id x, Id y) { return f.compute(b, Op::SEL, f.nodes[x].type, {condition, x, y}); };
        if (end.yes.block != end.no.block) {
            Id x = result(end.yes.block), y = result(end.no.block);
            if (x == none || y == none) {
                if (!selectStores(f, b, incoming)) continue;
            } else {
                end = {};
                f.ret(b, choose(x, y));
            }
        } else {
            if (incoming[end.yes.block] != 2) continue;
            const auto& yes = end.yes.arguments;
            auto [x, y] = std::ranges::mismatch(yes, end.no.arguments);
            // A second SEL would also be charged on paths where a
            // branch can fall through with no copies at all.
            if (x == yes.end() || !std::equal(x + 1, yes.end(), y + 1)) continue;
            const auto index = x - yes.begin();
            const Id other = *y;
            auto dest = std::move(end.yes);
            end = {};
            dest.arguments[index] = choose(dest.arguments[index], other);
            end = {End::jump, none, std::move(dest)};
        }
        changed = true;
    }
    if (changed) {
        refreshOrder(f, order);
        mergeChains(f, order);
    }
    return changed;
}
} // namespace advcc::ir
