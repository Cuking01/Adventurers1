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
    case POPCNT:
    case CLZ:
    case CTZ:
    case ROTL:
    case ROTR:
    case BFE:
    case SBFE:
    case BFI:
    case BSET:
    case BCLR:
    case BTOG:
    case BTEST:
    case BLSR:
    case BLSI:
    case GREV:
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
    case FRINT:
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

// In a simple counted loop, replace the counter itself rather than
// introducing a second recurrence. This also avoids new backedge copies.
struct Counters {
    const Motion& motion;
    Function& f;
    std::vector<std::size_t> uses;

    explicit Counters(const Motion& m) : motion(m), f(m.f) {}

    // Delay counting until the first candidate. A counter can be observable
    // through an edge argument, a terminator, or a use outside its loop.
    // Counts for each candidate's test, parameter and increment remain
    // valid. Each accepted body and its optional latch have no other
    // incoming edges. New values are private to the loop and its entry.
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
            f.nodes.size() > none - 5)
            return false;
        const Id pre = cfg.idom[head], body = header.end.yes.block;
        if (pre == body || !cfg.dominates(head, body) || cfg.predecessors[body].size() != 1 ||
            (preds[0] != pre && preds[1] != pre))
            return false;
        const Id latch = preds[0] == pre ? preds[1] : preds[0];
        if (f.blocks[latch].end.kind != End::jump || f.blocks[latch].end.yes.block != head)
            return false;
        if (latch != body) {
            // Allow a search to exit early. Only the continuing edge runs
            // the increment. No other path may enter that separate latch.
            const auto& incoming = cfg.predecessors[latch];
            if (f.blocks[body].end.kind != End::branch || incoming.size() != 1 || incoming[0] != body)
                return false;
        }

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
        const Id next = f.blocks[latch].end.yes.arguments[pos];
        const auto& step = f.nodes[next];
        if (f.nodes[init].kind != Kind::constant || motion.owner[next] != latch ||
            step.kind != Kind::compute || step.op != Op::ADD)
            return false;
        const Word start = f.nodes[init].data;
        if (start >= n) return false; // also excludes negative signed starts
        const Word trips = n - start;
        const Id one = other(step, i);
        if (one == none || f.nodes[one].kind != Kind::constant || f.nodes[one].data != 1) return false;
        if (uses.empty()) countUses();
        if (uses[test] != 1 || uses[next] != 1) return false;

        if (uses[i] == 2) {
            // No derived address to eliminate in these new loop shapes.
            if (start || latch != body) return false;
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
        if (!stride || stride > std::numeric_limits<Word>::max() / trips) return false;

        const auto result = f.nodes[derived].type;
        if (base == none) {
            if (result != type) return false;
        } else {
            // Computing the end pointer costs one instruction. Avoid
            // speculating it on an optional path or for a tiny loop.
            if (trips < (start || latch != body ? 8u : 4u) || entry.kind != End::jump ||
                result != Type::pointer ||
                f.nodes[base].type != Type::pointer || !cfg.dominates(motion.owner[base], pre))
                return false;
        }

        // Before iteration t the new parameter is base + (start+t)*stride
        // modulo 2^64. Only the distance (trips-t)*stride must fit. The
        // initial value and end may both wrap without an early equality.
        const Id delta = stride == 1 ? one : append(pre, {Kind::constant, type, stride});
        if (start && stride != 1) init = append(pre, {Kind::constant, type, start * stride});
        // Express the endpoint as a distance from the initial pointer.
        // This gives the backend a known nonempty first test and avoids
        // keeping the original base address alive just to form the limit.
        Id limit = append(pre, {Kind::constant, type, (base == none ? n : trips) * stride});
        if (base != none) {
            init = start ? append(pre, {Kind::compute, Type::pointer, 0, {base, init}, Op::ADD}) : base;
            limit = append(pre, {Kind::compute, Type::pointer, 0, {init, limit}, Op::ADD});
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

    bool validMaskUses(Id h, Id input, Id shift, Id step, bool& keepIndex) const {
        // The mask must be available at entry. The only additional uses of i
        // allowed are inside the body, never after the unsigned/signed test
        // has failed (the rewritten loop may stop at a smaller i).
        bool available = false;
        const auto& cfg = motion.cfg;
        const Id pre = cfg.idom[h], guard = f.blocks[h].end.yes.block;
        const Id condition = f.blocks[h].end.value, bit = f.blocks[guard].end.value;
        const Id i = f.nodes[condition].inputs[0];
        for (Id b : cfg.order) {
            const auto& block = f.blocks[b];
            auto allowed = [&](Id user, Id v) {
                if (v == bit || v == condition) return false;
                if (v == shift) return user == bit;
                if (v != i || user == condition || user == step || user == shift) return true;
                keepIndex = true;
                return cfg.dominates(guard, b);
            };
            if (cfg.dominates(b, pre) && std::ranges::find(block.parameters, input) != block.parameters.end())
                available = true;
            for (Id id : block.code) {
                if (id == input && cfg.dominates(b, pre)) available = true;
                for (Id v : f.nodes[id].inputs)
                    if (!allowed(id, v)) return false;
            }
            if (b != h && b != guard && !allowed(none, block.end.value)) return false;
            for (const auto* e : {&block.end.yes, &block.end.no})
                for (Id v : e->arguments)
                    if (!allowed(none, v)) return false;
        }
        return available;
    }

    // If an inactive slot only advances i, no operation is observable after
    // the last set bit of the input. A shifting word becomes the loop guard.
    bool maskedLoop(Id h, unsigned& scans) {
        const auto& cfg = motion.cfg;
        auto& head = f.blocks[h];
        const auto& preds = cfg.predecessors[h];
        if (!scans || preds.size() != 2 || head.end.kind != End::branch || head.parameters.empty() ||
            head.parameters.size() > 32 || f.nodes.size() > none - 5)
            return false;
        const Id pre = cfg.idom[h], guard = head.end.yes.block;
        if (pre == guard || cfg.predecessors[guard].size() != 1 || (preds[0] != pre && preds[1] != pre))
            return false;
        const Id latch = preds[0] == pre ? preds[1] : preds[0];
        auto& entry = f.blocks[pre].end;
        auto& test = f.blocks[guard];
        auto& back = f.blocks[latch];
        if (entry.kind != End::jump || back.end.kind != End::jump || test.end.kind != End::branch ||
            test.end.no.block != latch || !cfg.dominates(guard, latch) || !test.parameters.empty())
            return false;

        const Id condition = head.end.value, bit = test.end.value;
        const auto& cmp = f.nodes[condition];
        if (cmp.kind != Kind::compute || (cmp.op != Op::ULT && cmp.op != Op::SLT) ||
            f.nodes[bit].kind != Kind::compute || f.nodes[bit].op != Op::AND)
            return false;
        const Id i = cmp.inputs[0], bound = cmp.inputs[1];
        const auto n = f.nodes[bound].data;
        const auto pos = f.nodes[i].data;
        const Type type = f.nodes[i].type;
        if ((type != Type::i64 && type != Type::u64) || f.nodes[bound].kind != Kind::constant || n < 4 ||
            n > 64 || pos >= head.parameters.size() || head.parameters[pos] != i)
            return false;
        const auto literal = [&](Id v, Word c) {
            return f.nodes[v].kind == Kind::constant && f.nodes[v].data == c;
        };
        const Id step = back.end.yes.arguments[pos];
        const auto& inc = f.nodes[step];
        if (!literal(entry.yes.arguments[pos], 0) || inc.kind != Kind::compute || inc.op != Op::ADD ||
            inc.inputs[0] != i || !literal(inc.inputs[1], 1))
            return false;
        // Recognize both bits & (1 << i) and (bits >> i) & 1.
        Id shift = f.nodes[bit].inputs[0], input = f.nodes[bit].inputs[1];
        auto shifted = [&](Id v) {
            const auto& s = f.nodes[v];
            return s.kind == Kind::compute && (s.op == Op::SHL || s.op == Op::SHR) && s.inputs[1] == i;
        };
        if (!shifted(shift)) std::swap(shift, input);
        if (!shifted(shift)) return false;
        Id one = f.nodes[shift].inputs[0];
        if (f.nodes[shift].op == Op::SHR) std::swap(one, input);
        if (!literal(one, 1)) return false;

        auto only = [&](const Block& block, Id a, Id b = none) {
            unsigned missing = b == none ? 1 : 2;
            for (Id id : block.code) {
                if (id == a || id == b)
                    --missing;
                else if (f.nodes[id].kind != Kind::constant)
                    return false;
            }
            return missing == 0;
        };
        if (!only(head, condition) || !only(test, shift, bit) || !only(back, step)) return false;
        // Follow the false edge through the latch's simultaneous assignments.
        // Every other header parameter must come back unchanged.
        for (std::size_t j = 0; j < head.parameters.size(); ++j) {
            if (j == pos) continue;
            Id v = back.end.yes.arguments[j];
            const auto q = f.nodes[v].data;
            if (q < back.parameters.size() && back.parameters[q] == v) v = test.end.no.arguments[q];
            if (v != head.parameters[j]) return false;
        }
        --scans;
        bool keepIndex = false;
        if (!validMaskUses(h, input, shift, step, keepIndex)) return false;

        const Type maskType = keepIndex ? Type::u64 : type;
        const Word low = n == 64 ? ~Word{} : (Word(1) << n) - 1;
        const auto& source = f.nodes[input];
        const bool bounded = n == 64 || (source.kind == Kind::compute && source.op == Op::AND &&
                                         f.nodes[source.inputs[1]].kind == Kind::constant &&
                                         f.nodes[source.inputs[1]].data <= low);
        Id start = input;
        if (!bounded || source.type != maskType) {
            const Id mask = append(pre, {Kind::constant, Type::u64, low});
            start = append(pre, {Kind::compute, maskType, 0, {input, mask}, Op::AND});
        }
        const Id delta = append(pre, {Kind::constant, Type::u64, 1});
        const Id active = keepIndex ? f.parameter(h, maskType) : i;
        Node advance{Kind::compute, maskType, 0, {active, delta}, Op::SHR};
        if (keepIndex) {
            entry.yes.arguments.push_back(start);
            back.end.yes.arguments.push_back(append(latch, std::move(advance)));
        } else {
            entry.yes.arguments[pos] = start;
            f.nodes[step] = std::move(advance);
        }
        std::erase(head.code, condition);
        head.end.value = active;
        std::erase(test.code, shift);
        f.nodes[bit] = {Kind::compute, Type::u64, 0, {active, delta}, Op::AND};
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
    unsigned scans = 4;
    for (Id b : motion.cfg.order)
        changed |= counters.maskedLoop(b, scans);
    return changed;
}

} // namespace advcc::ir
