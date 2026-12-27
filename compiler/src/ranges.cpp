#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"

#include <algorithm>
#include <bit>

namespace advcc::ir {
namespace {
constexpr Word all = ~Word(0);
constexpr Word sign = Word(1) << 63;

bool integer(Type type) {
    return type == Type::i64 || type == Type::u64 || type == Type::mask;
}

bool comparison(const Node& n) {
    using enum Op;
    if (n.kind != Kind::compute) return false;
    const Op op = n.op;
    return op == EQ || op == NE || op == ULT || op == ULE || op == SLT || op == SLE;
}

struct Bounds {
    Word lo = 0, hi = all;
    void intersect(Bounds b) {
        lo = std::max(lo, b.lo);
        hi = std::min(hi, b.hi);
    }
    bool disjoint(Bounds b) const { return hi < b.lo || lo > b.hi; }
};

// Signed order is unsigned order with the top bit flipped. Never perform
// potentially overflowing host signed arithmetic, even on impossible paths.
struct Fact {
    Word one = 0, zero = 0; // bits known to be set or clear
    Bounds u{}, s{};
    bool exact() const { return u.lo == u.hi; }
    static Fact literal(Word v) { return {v, ~v, {v, v}, {v ^ sign, v ^ sign}}; }

    void tighten() {
        u.intersect({one, ~zero});
        s.intersect({(one & ~sign) | (zero & sign), ~((zero & ~sign) | (one & sign))});
        // Conversion to the other order is contiguous only within one
        // half of the addressable integer range.
        if (!((u.lo ^ u.hi) & sign)) s.intersect({u.lo ^ sign, u.hi ^ sign});
        if (!((s.lo ^ s.hi) & sign)) u.intersect({s.lo ^ sign, s.hi ^ sign});
        // The high prefix shared by both endpoints holds on the interval.
        const Word high = std::bit_floor(u.lo ^ u.hi);
        const Word fixed = high ? ~(high | (high - 1)) : all;
        one |= fixed & u.lo;
        zero |= fixed & ~u.lo;
        if ((one & zero) || u.lo > u.hi || s.lo > s.hi) *this = {};
    }
};

Fact compare(Op op, const Fact& a, const Fact& b) {
    using enum Op;
    auto mask = [](bool value) { return Fact::literal(value ? all : 0); };
    if (op == EQ || op == NE) {
        if (a.exact() && b.exact()) return mask((a.u.lo == b.u.lo) == (op == EQ));
        if ((a.one & b.zero) || (b.one & a.zero) || a.u.disjoint(b.u) || a.s.disjoint(b.s))
            return mask(op == NE);
    } else {
        const bool biased = op == SLT || op == SLE;
        const auto x = biased ? a.s : a.u;
        const auto y = biased ? b.s : b.u;
        const bool strict = op == SLT || op == ULT;
        if (strict ? x.hi < y.lo : x.hi <= y.lo) return mask(true);
        if (strict ? x.lo >= y.hi : x.lo > y.hi) return mask(false);
    }
    return {};
}

struct Analysis {
    Function& f;
    const CFG cfg;
    std::vector<Fact> facts;
    std::vector<std::pair<Id, Fact>> undo;

    explicit Analysis(Function& fn) : f(fn), cfg(fn), facts(fn.nodes.size()) {}

    Fact infer(const Node& n) const {
        using enum Op;
        if (!integer(n.type)) return {};
        if (n.kind == Kind::constant) return Fact::literal(n.data);
        if (n.kind != Kind::compute) return {};
        for (Id id : n.inputs)
            if (!integer(f.nodes[id].type)) return {};
        const Fact& a = facts[n.inputs[0]];
        const Fact b = n.inputs.size() >= 2 ? facts[n.inputs[1]] : Fact{};
        if (comparison(n)) return compare(n.op, a, b);
        Fact r;
        switch (n.op) {
        case MOV:
            return a;
        case NEG:
            if (a.exact()) return Fact::literal(-a.u.lo);
            // The frontend converts comparison masks to 0/1 with NEG.
            // A parameter of type mask alone does not imply that property.
            if (comparison(f.nodes[n.inputs[0]])) r.u.hi = 1;
            break;
        case AND:
            r.one = a.one & b.one;
            r.zero = a.zero | b.zero;
            r.u.hi = std::min(a.u.hi, b.u.hi);
            break;
        case OR:
            r.one = a.one | b.one;
            r.zero = a.zero & b.zero;
            r.u.lo = std::max(a.u.lo, b.u.lo);
            break;
        case XOR:
            r.one = (a.one & b.zero) | (a.zero & b.one);
            r.zero = (a.zero & b.zero) | (a.one & b.one);
            break;
        case NOT:
            r.one = a.zero;
            r.zero = a.one;
            break;
        case SHL:
        case SHR:
        case SAR: {
            if (!b.exact()) return {};
            const auto k = b.u.lo & 63;
            if (n.op == SHL) {
                r.one = a.one << k;
                r.zero = (a.zero << k) | ~(all << k);
            } else {
                r.one = a.one >> k;
                r.zero = a.zero >> k;
                if (n.op == SHR || (a.zero & sign))
                    r.zero |= ~(all >> k);
                else if (a.one & sign)
                    r.one |= ~(all >> k);
            }
            break;
        }
        case ADD:
        case SUB: {
            // Translation modulo 2^64. Discard an interval if it wraps
            // across the endpoint of the corresponding ordering.
            if (!b.exact()) return {};
            const Word delta = n.op == ADD ? b.u.lo : -b.u.lo;
            const Word lo = a.u.lo + delta, hi = a.u.hi + delta;
            if (lo <= hi) r.u = {lo, hi};
            if ((lo ^ sign) <= (hi ^ sign)) r.s = {lo ^ sign, hi ^ sign};
            break;
        }
        case UREM:
            if (b.exact() && b.u.lo) r.u.hi = std::min(a.u.hi, b.u.lo - 1);
            break;
        default:
            return {};
        }
        r.tighten();
        return r;
    }

    void restrictValue(Id id, Fact fact) {
        fact.tighten();
        undo.emplace_back(id, facts[id]);
        facts[id] = fact;
    }

    void assume(Id condition, bool taken) {
        const Node& n = f.nodes[condition];
        if (!integer(n.type)) return;
        Fact value = facts[condition];
        if (!taken)
            value = Fact::literal(0);
        else if (comparison(n))
            value = Fact::literal(all);
        else
            value.u.lo = std::max(value.u.lo, Word(1));
        restrictValue(condition, value);
        if (n.kind != Kind::compute || n.inputs.size() != 2) return;
        Id x = n.inputs[0], y = n.inputs[1];
        if (!integer(f.nodes[x].type) || !integer(f.nodes[y].type) || x == y) return;
        if (n.op == Op::AND) {
            if (!facts[y].exact()) std::swap(x, y);
            if (!facts[y].exact()) return;
            Fact bits = facts[x];
            Word mask = facts[y].u.lo;
            if (!taken)
                bits.zero |= mask;
            else if (std::has_single_bit(mask))
                bits.one |= mask;
            restrictValue(x, bits);
        } else if (n.op == Op::EQ || n.op == Op::NE) {
            if (taken != (n.op == Op::EQ)) return;
            if (facts[x].exact())
                restrictValue(y, facts[x]);
            else if (facts[y].exact())
                restrictValue(x, facts[y]);
        } else if (comparison(n)) {
            // A failed x < y is y <= x. The same reversal applies to <=.
            const bool strict = (n.op == Op::ULT || n.op == Op::SLT) == taken;
            if (!taken) std::swap(x, y);
            Fact a = facts[x], b = facts[y];
            const bool biased = n.op == Op::SLT || n.op == Op::SLE;
            auto& left = biased ? a.s : a.u;
            auto& right = biased ? b.s : b.u;
            if (strict && (!right.hi || left.lo == all)) return;
            left.hi = std::min(left.hi, right.hi - strict);
            right.lo = std::max(right.lo, left.lo + strict);
            restrictValue(x, a);
            restrictValue(y, b);
        }
    }

    bool branch(Terminator& t) const {
        if (t.kind != End::branch) return false;
        const Id original = t.value;
        for (int depth = 0; depth < 8; ++depth) {
            const Fact& fact = facts[t.value];
            if (!fact.u.hi || fact.u.lo) {
                Edge selected = fact.u.lo ? std::move(t.yes) : std::move(t.no);
                t = {End::jump, none, std::move(selected)};
                return true;
            }
            // Branches test nonzero directly. Bypass normalization here
            // only, retaining the full value for any other SSA uses.
            const Node& n = f.nodes[t.value];
            if (n.kind != Kind::compute || !integer(n.type)) break;
            Id x = n.inputs[0];
            if (!integer(f.nodes[x].type)) break;
            if (n.op == Op::NEG || n.op == Op::MOV) {
                t.value = x;
            } else if (n.op == Op::EQ || n.op == Op::NE) {
                Id y = n.inputs[1];
                if (!integer(f.nodes[y].type)) break;
                if (!facts[x].u.hi)
                    t.value = y;
                else if (!facts[y].u.hi)
                    t.value = x;
                else
                    break;
                if (n.op == Op::EQ) std::swap(t.yes, t.no);
            } else
                break;
        }
        return t.value != original;
    }

    bool run() {
        // Scope edge facts to the dominated subtree. At every join (even
        // duplicate edges) and loop header, block parameters start unknown.
        constexpr auto enter = std::size_t(-1);
        std::vector<std::pair<Id, std::size_t>> stack{{0, enter}};
        bool changed = false;
        while (!stack.empty()) {
            auto [b, restore] = stack.back();
            stack.pop_back();
            if (restore != enter) {
                while (undo.size() > restore) {
                    const auto& [id, fact] = undo.back();
                    facts[id] = fact;
                    undo.pop_back();
                }
                continue;
            }
            stack.emplace_back(b, undo.size());
            if (cfg.predecessors[b].size() == 1) {
                const auto& from = f.blocks[cfg.predecessors[b][0]].end;
                if (from.kind == End::branch) assume(from.value, from.yes.block == b);
            }
            auto& block = f.blocks[b];
            for (Id id : block.code) {
                Node& n = f.nodes[id];
                facts[id] = infer(n);
                if (comparison(n) && facts[id].exact()) {
                    n = {Kind::constant, n.type, facts[id].u.lo};
                    changed = true;
                }
            }
            changed |= branch(block.end);
            for (Id child : cfg.children[b])
                stack.emplace_back(child, enter);
        }
        return changed;
    }
};
} // namespace

bool simplifyRanges(Function& f) {
    return Analysis(f).run();
}

} // namespace advcc::ir
