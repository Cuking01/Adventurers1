#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"

#include <algorithm>
#include <limits>

namespace advcc::ir {
namespace {
// A loop may execute zero times. Only speculate instructions that always
// produce a value, even for arbitrary argument bits. Opt new opcodes in.
bool total(Op op) {
    using enum Op;
    switch (op) {
    case MOV:
    case ADD:
    case SUB:
    case MUL:
    case NEG:
    case IADD3:
    case IMAD:
    case AND:
    case OR:
    case XOR:
    case NOT:
    case SHL:
    case SHR:
    case SAR:
    case LOP3:
    case SMIN:
    case SMAX:
    case UMIN:
    case UMAX:
    case EQ:
    case NE:
    case ULT:
    case ULE:
    case SLT:
    case SLE:
    case SEL:
    case FADD:
    case FSUB:
    case FMUL:
    case FMAD:
    case FNEG:
    case FABS:
    case FTEST:
    case FMIN:
    case FMAX:
    case FLT:
    case FLE:
    case FEQ:
    case I2F:
    case U2F:
        return true;
    default:
        return false;
    }
}

struct Motion {
    Function& f;
    const CFG cfg;
    std::vector<Id> owner;
    std::vector<Id> path;
    std::size_t work;
    // Bound new loop-spanning live ranges. The backend keeps their slots
    // through the last backwards edge, including across any nested loops.
    unsigned remaining = 32;

    explicit Motion(Function& fn)
        : f(fn), cfg(fn), owner(fn.nodes.size(), none), work(4 * (fn.nodes.size() + fn.blocks.size())) {
        for (Id b : cfg.order) {
            for (Id id : f.blocks[b].parameters)
                owner[id] = b;
            for (Id id : f.blocks[b].code)
                owner[id] = b;
        }
    }

    bool loop(Id header) {
        const auto& preds = cfg.predecessors[header];
        if (preds.size() != 2 || !remaining) return false;
        Id pre = preds[0], latch = preds[1];
        if (cfg.dominates(header, pre)) std::swap(pre, latch);
        if (cfg.idom[header] != pre || f.blocks[pre].end.kind != End::jump || !cfg.dominates(header, latch))
            return false;

        // Every repeated iteration passes through the dominators of the
        // unique latch. Skip optional branches, and cap rescans of deeply
        // nested loops. A failed scan has made no changes to the function.
        path.clear();
        for (Id b = latch;; b = cfg.idom[b]) {
            const auto cost = f.blocks[b].code.size() + 1;
            if (cost > work) return false;
            work -= cost;
            path.push_back(b);
            if (b == header) break;
        }

        unsigned slots = std::min(remaining, 6u);
        auto& dest = f.blocks[pre].code;
        const auto oldSize = dest.size();
        auto move = [&](Id id) {
            owner[id] = pre;
            dest.push_back(id);
            if (f.nodes[id].kind == Kind::compute || f.nodes[id].kind == Kind::local) {
                --remaining;
                --slots;
            }
        };
        auto available = [&](Id id) { return cfg.dominates(owner[id], pre); };
        // Visit definitions first. All inputs either dominate the preheader
        // or are defined on this path, by SSA dominance. Bring literals and
        // address leaves along only when needed by a movable computation.
        for (auto i = path.rbegin(); i != path.rend() && slots; ++i) {
            for (Id id : f.blocks[*i].code) {
                if (!slots) break;
                const Node& n = f.nodes[id];
                if (n.kind != Kind::compute || !total(n.op)) continue;
                unsigned cost = 1;
                for (Id input : n.inputs) {
                    if (available(input)) continue;
                    const auto kind = f.nodes[input].kind;
                    if (kind == Kind::local)
                        ++cost;
                    else if (kind != Kind::global && kind != Kind::constant) {
                        cost = slots + 1;
                        break;
                    }
                }
                if (cost > slots) continue;
                for (Id input : n.inputs)
                    if (!available(input)) move(input);
                move(id);
            }
        }
        if (dest.size() == oldSize) return false;
        for (Id b : path)
            std::erase_if(f.blocks[b].code, [&](Id id) { return owner[id] != b; });
        return true;
    }
};

// In a straight-line counted loop, replace the counter itself rather than
// introducing a second recurrence. This also avoids new backedge copies.
struct Counters {
    const Motion& motion;
    Function& f;
    std::vector<std::size_t> uses;

    explicit Counters(const Motion& m) : motion(m), f(m.f) {}

    // Delay counting until the first candidate. A counter can be observable
    // through an edge argument, a terminator, or a use outside its loop.
    // Counts for each candidate's test, parameter and increment remain
    // valid. The one-block bodies are disjoint and only use new values
    // in their own loop and on its entry edge.
    void countUses() {
        uses.resize(f.nodes.size());
        for (Id b : motion.cfg.order) {
            const auto& block = f.blocks[b];
            for (Id id : block.code)
                for (Id input : f.nodes[id].inputs)
                    ++uses[input];
            if (block.end.value != none) ++uses[block.end.value];
            for (const auto* edge : {&block.end.yes, &block.end.no})
                for (Id arg : edge->arguments)
                    ++uses[arg];
        }
    }

    Id append(Id block, Node node) {
        Id id = static_cast<Id>(f.nodes.size());
        f.nodes.push_back(std::move(node));
        f.blocks[block].code.push_back(id);
        return id;
    }

    static Id other(const Node& n, Id i) {
        if (n.inputs[0] == i) return n.inputs[1];
        if (n.inputs[1] == i) return n.inputs[0];
        return none;
    }

    struct Scaled {
        Id value = none, base = none;
        Word stride = 0;
    };

    // Identify a single additional use, as k*i or base+k*i.
    Scaled match(Id body, Id i, Id next) const {
        for (Id id : f.blocks[body].code) {
            const auto& value = f.nodes[id];
            if (id == next || value.kind != Kind::compute || value.inputs.size() < 2) continue;
            const Id factor = other(value, i);
            if (factor == none) continue;
            if (value.op == Op::ADD) return {id, factor, 1};
            if (f.nodes[factor].kind != Kind::constant) return {};
            const Word k = f.nodes[factor].data;
            if (value.op == Op::MUL) return {id, none, k};
            if (value.op == Op::IMAD) return {id, value.inputs[2], k};
            if (value.op == Op::SHL && value.inputs[0] == i) return {id, none, Word{1} << (k & 63)};
            return {};
        }
        return {};
    }

    bool loop(Id head) {
        auto& header = f.blocks[head];
        const auto& cfg = motion.cfg;
        const auto& preds = cfg.predecessors[head];
        if (preds.size() != 2 || header.end.kind != End::branch || header.parameters.empty() ||
            f.nodes.size() > none - 3)
            return false;
        Id pre = cfg.idom[head], body = header.end.yes.block;
        if (pre == body || !cfg.dominates(head, body) || cfg.predecessors[body].size() != 1 ||
            f.blocks[body].end.kind != End::jump || f.blocks[body].end.yes.block != head ||
            (preds[0] != pre && preds[1] != pre))
            return false;

        const Id test = header.end.value;
        const auto& cmp = f.nodes[test];
        if (cmp.kind != Kind::compute || (cmp.op != Op::ULT && cmp.op != Op::SLT) ||
            motion.owner[test] != head)
            return false;
        const Id i = cmp.inputs[0], bound = cmp.inputs[1];
        const auto type = f.nodes[i].type;
        if (f.nodes[i].kind != Kind::parameter || motion.owner[i] != head ||
            (type != Type::i64 && type != Type::u64) || f.nodes[bound].kind != Kind::constant)
            return false;
        const auto n = f.nodes[bound].data;
        if (!n || (cmp.op == Op::SLT && (n >> 63))) return false;

        auto& entry = f.blocks[pre].end;
        const auto pos = f.nodes[i].data;
        Id& init = (entry.yes.block == head ? entry.yes : entry.no).arguments[pos];
        const Id next = f.blocks[body].end.yes.arguments[pos];
        const auto& step = f.nodes[next];
        if (f.nodes[init].kind != Kind::constant || f.nodes[init].data || motion.owner[next] != body ||
            step.kind != Kind::compute || step.op != Op::ADD)
            return false;
        const Id one = other(step, i);
        if (one == none || f.nodes[one].kind != Kind::constant || f.nodes[one].data != 1) return false;
        if (uses.empty()) countUses();
        if (uses[test] != 1 || uses[next] != 1) return false;

        if (uses[i] == 2) {
            // Only the test and increment see i. Count from n down to zero
            // and branch on the remaining count directly.
            init = f.nodes[bound].type == type && cfg.dominates(motion.owner[bound], pre)
                       ? bound
                       : append(pre, {Kind::constant, type, n});
            header.end.value = i;
            std::erase(header.code, test);
            f.nodes[next].op = Op::SUB;
            f.nodes[next].inputs = {i, one};
            return true;
        }
        if (uses[i] != 3) return false;
        const auto [derived, base, stride] = match(body, i, next);
        if (!stride || stride > std::numeric_limits<Word>::max() / n) return false;

        const auto result = f.nodes[derived].type;
        if (base == none) {
            if (result != type) return false;
        } else {
            // Computing the end pointer costs one instruction. Avoid
            // speculating it on an optional path or for a tiny loop.
            if (n < 4 || entry.kind != End::jump || result != Type::pointer ||
                f.nodes[base].type != Type::pointer || !cfg.dominates(motion.owner[base], pre))
                return false;
        }

        // Before iteration t the new parameter is base + t*stride modulo
        // 2^64. Even if base causes wraparound, its distance to the endpoint
        // is in [1, UINT64_MAX] for every t < n, so NE is exact.
        const Id delta = stride == 1 ? one : append(pre, {Kind::constant, type, stride});
        Id limit = append(pre, {Kind::constant, type, n * stride});
        if (base != none) {
            init = base;
            limit = append(pre, {Kind::compute, Type::pointer, 0, {base, limit}, Op::ADD});
        }
        f.nodes[test].op = Op::NE;
        f.nodes[test].inputs = {derived, limit};
        f.nodes[next].type = result;
        f.nodes[next].inputs = {derived, delta};
        // Reuse the old derived ID so all consumers still see the same
        // SSA value, now defined in the dominating header.
        std::erase(f.blocks[body].code, derived);
        header.parameters[pos] = derived;
        f.nodes[derived] = {Kind::parameter, result, pos};
        return true;
    }
};

} // namespace

bool hoistInvariants(Function& f) {
    if (f.blocks.size() <= 1) return false;
    Motion motion(f);
    bool changed = false;
    // Process inner loops first. An outer loop can then move newly exposed
    // invariants further, using the updated owner for every definition.
    for (auto i = motion.cfg.order.rbegin(); i != motion.cfg.order.rend(); ++i)
        changed |= motion.loop(*i);
    // Reuse the dominators and updated owners. No loop rewrite changes
    // control-flow edges or moves any memory operation.
    Counters counters(motion);
    for (Id b : motion.cfg.order)
        changed |= counters.loop(b);
    return changed;
}

} // namespace advcc::ir
