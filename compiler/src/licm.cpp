#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"

#include <algorithm>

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
} // namespace

bool hoistInvariants(Function& f) {
    if (f.blocks.size() <= 1) return false;
    Motion motion(f);
    bool changed = false;
    // Process inner loops first. An outer loop can then move newly exposed
    // invariants further, using the updated owner for every definition.
    for (auto i = motion.cfg.order.rbegin(); i != motion.cfg.order.rend(); ++i)
        changed |= motion.loop(*i);
    return changed;
}

} // namespace advcc::ir
