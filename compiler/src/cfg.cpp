#include "advcc/optimize.hpp"

#include <algorithm>

namespace advcc::ir {
namespace {

// A first-discovery order puts every dominator before its uses. This pass
// doesn't need to construct a dominator tree or a full predecessor list.
std::vector<Id> reachable(const Function& f) {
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
    return order;
}

bool bypassJumps(Function& f, std::vector<Id>& order) {
    enum State : unsigned char { keep, candidate, active, forward };
    std::vector<State> state(f.blocks.size(), keep);
    std::vector<Id> owner(f.nodes.size(), none);
    for (Id b : order) {
        const auto& block = f.blocks[b];
        if (!b || !block.code.empty() || block.end.kind != End::jump || block.end.yes.block == b) continue;
        state[b] = candidate;
        for (Id p : block.parameters)
            owner[p] = b;
    }
    // A block parameter can be used directly by a dominated block. Only
    // parameters confined to the outgoing edge can disappear by composition.
    for (Id b : order) {
        auto use = [&](Id id) {
            if (id != none && owner[id] != none && owner[id] != b) state[owner[id]] = keep;
        };
        const auto& block = f.blocks[b];
        for (Id id : block.code)
            for (Id input : f.nodes[id].inputs)
                use(input);
        use(block.end.value);
        for (auto edge : {&block.end.yes, &block.end.no})
            for (Id arg : edge->arguments)
                use(arg);
    }

    // Outgoing arguments are parallel copies. Resolve every parameter
    // against the unmodified incoming edge, even for a backedge permutation.
    auto redirect = [&](Edge& e) {
        if (e.block == none || state[e.block] != forward) return;
        Edge result = f.blocks[e.block].end.yes;
        for (Id& arg : result.arguments)
            if (owner[arg] == e.block) arg = e.arguments[f.nodes[arg].data];
        e = std::move(result);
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
            redirect(block.end.yes);
            if (state[id] == keep) continue;
            // Bound growth per incoming edge. A wide join after a long
            // chain of narrow jumps must not cost width * chain length.
            state[id] = block.end.yes.arguments.size() <= block.parameters.size() + 8 ? forward : keep;
        }
    }
    for (Id b : order) {
        if (state[b] == forward) continue;
        redirect(f.blocks[b].end.yes);
        redirect(f.blocks[b].end.no);
    }
    return std::erase_if(order, [&](Id b) {
               if (state[b] != forward) return false;
               f.blocks[b] = {};
               return true;
           }) != 0;
}

bool mergeChains(Function& f, const std::vector<Id>& order) {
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
} // namespace

bool simplifyCFG(Function& f) {
    if (f.blocks.size() == 1) return false;
    auto order = reachable(f);
    bool changed = false;
    // Merging can expose identical arms and new forwarding blocks. Bound
    // rounds so deeply nested diamonds cannot require quadratic rescans.
    for (int round = 0; round < 4 && order.size() > 1; ++round) {
        bool progress = bypassJumps(f, order);
        progress |= mergeChains(f, order);
        if (!progress) break;
        changed = true;
        std::erase_if(order, [&](Id b) { return f.blocks[b].end.kind == End::missing; });
    }
    return changed;
}
} // namespace advcc::ir
