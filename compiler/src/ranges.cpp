#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "opcodes.hpp"

#include <algorithm>
#include <bit>

namespace advcc::ir {
namespace {
constexpr Word all = ~Word(0);
constexpr Word sign = Word(1) << 63;

bool integer(Type type) {
    return type == Type::i64 || type == Type::u64 || type == Type::mask || type == Type::pointer;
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

// Zero is never addressable. An admitted direct cell, or an indirect
// address on the normal continuation of a load/store, also fits Index.
// No such assumption applies to an arbitrary pointer-typed word.
constexpr Bounds addresses{1, Word(~Index{}) - 1};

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

// Interpret a successful (or failed) comparison as one inclusive bound.
// Bias signed constants to do all endpoint arithmetic in unsigned order.
struct Limit {
    Id input = none;
    Word bias = 0, endpoint = 0;
    bool lower = false;
};

Limit limit(const Function& f, Id test, bool taken) {
    const auto& cmp = f.nodes[test];
    if (!comparison(cmp) || cmp.op == Op::EQ || cmp.op == Op::NE) return {};
    Id x = cmp.inputs[0], y = cmp.inputs[1];
    if (!taken) std::swap(x, y);
    const bool lower = f.nodes[x].kind == Kind::constant;
    if (lower) std::swap(x, y);
    if (!integer(f.nodes[x].type) || f.nodes[x].kind == Kind::constant || f.nodes[y].kind != Kind::constant)
        return {};
    const Word bias = cmp.op == Op::SLT || cmp.op == Op::SLE ? sign : 0;
    Word end = f.nodes[y].data ^ bias;
    if ((cmp.op == Op::SLT || cmp.op == Op::ULT) == taken) {
        if (end == (lower ? all : 0)) return {};
        end = lower ? end + 1 : end - 1;
    }
    return {x, bias, end, lower};
}

// For a && b, reaching b requires a. For a || b it requires !a, so
// match !a && !b and negate the result. Handle both a materialized
// boolean at a join and a shared destination of two branches.
bool foldInterval(Function& f, const CFG& cfg, Id b, bool take) {
    auto& block = f.blocks[b];
    auto& t = block.end;
    if (t.kind != End::branch) return false;
    const Edge& via = take ? t.yes : t.no;
    Edge& skip = take ? t.no : t.yes;
    const Id mid = via.block;
    if (mid == b || mid == skip.block || cfg.predecessors[mid].size() != 1 || !via.arguments.empty())
        return false;
    auto& second = f.blocks[mid];
    const auto& next = second.end;
    const bool valueJoin = next.kind == End::jump;
    Id test;
    bool normalize = false, nextTake = take;
    if (valueJoin) {
        if (next.yes.block != skip.block || skip.arguments.size() != 1) return false;
        Id left = skip.arguments.front(), right = next.yes.arguments.front();
        normalize = f.nodes[left].op == Op::NEG;
        if (normalize) {
            if (f.nodes[right].op != Op::NEG) return false;
            left = f.nodes[left].inputs[0];
            right = f.nodes[right].inputs[0];
        }
        if (left != t.value) return false;
        test = right;
    } else {
        if (next.kind != End::branch) return false;
        auto matches = [&](const Edge& e) { return e.block == skip.block && e.arguments == skip.arguments; };
        if (matches(next.no))
            nextTake = true;
        else if (matches(next.yes))
            nextTake = false;
        else
            return false;
        test = next.value;
    }
    auto lo = limit(f, t.value, take), hi = limit(f, test, nextTake);
    if (lo.input == none || lo.input != hi.input || lo.bias != hi.bias || lo.lower == hi.lower) return false;
    if (hi.lower) std::swap(lo, hi);
    const Word base = lo.endpoint ^ lo.bias;
    const bool singleton = lo.endpoint == hi.endpoint;
    // Two conditional jumps may already exit in one instruction.
    // Only materialized booleans pay for a separate subtraction.
    if (lo.endpoint > hi.endpoint || (!valueJoin && base && !singleton)) return false;

    // The short-circuited arm may not read memory, call out or fault.
    // Keep the old definitions available for any other dominated uses.
    for (Id id : second.code) {
        const auto& n = f.nodes[id];
        if (n.kind != Kind::constant && id != test && !(n.op == Op::NEG && n.inputs[0] == test)) return false;
    }
    Edge dest = std::move(skip);
    t = {};
    block.code.insert(block.code.end(), second.code.begin(), second.code.end());
    Id diff = lo.input;
    if (base && !singleton) diff = f.compute(b, Op::SUB, Type::u64, {diff, f.constant(b, base, Type::u64)});
    Id bound = f.constant(b, singleton ? base : hi.endpoint - lo.endpoint, Type::u64);
    // Subtraction modulo 2^64 works even when a signed interval crosses zero.
    const bool outside = valueJoin && !take;
    if (outside) std::swap(diff, bound);
    const Op op = singleton ? (outside ? Op::NE : Op::EQ) : (outside ? Op::ULT : Op::ULE);
    const Type result = valueJoin ? f.nodes[dest.arguments.front()].type : Type::mask;
    Id answer = f.compute(b, op, normalize ? Type::mask : result, {diff, bound});
    if (normalize) answer = f.compute(b, Op::NEG, result, {answer});
    if (valueJoin)
        f.jump(b, dest.block, {answer});
    else
        f.branch(b, answer, nextTake ? next.yes : next.no, std::move(dest));
    second = {};
    return true;
}

// A fixed-size copy often survives as a loop even for a one-cell result.
// If the first test enters the body and the second leaves it, route the
// incoming edge straight to the body. Keep the header *after* the body:
// its parameter and comparison then have their final values at every exit
// use. No memory access or potentially trapping instruction is duplicated,
// moved across another such instruction, or made unconditional.
bool singleTrip(Function& f, const CFG& cfg, Id header, bool positive) {
    auto& h = f.blocks[header];
    auto& end = h.end;
    const auto& pred = cfg.predecessors[header];
    if (end.kind != End::branch || pred.size() != 2 || h.parameters.size() != 1 ||
        h.code.empty() || h.code.back() != end.value)
        return false;
    auto first = std::ranges::find_if(h.code, [&](Id id) { return f.nodes[id].kind != Kind::constant; });
    if (first == h.code.end() || h.code.end() - first > 2 || !comparison(f.nodes[*first])) return false;
    const Id testId = *first;
    if (h.code.end() - first == 2) {
        // A source-level bool is often normalized to 0/1 before branching.
        const auto& guard = f.nodes[end.value];
        if ((guard.op != Op::NEG && guard.op != Op::MOV) || guard.inputs[0] != testId)
            return false;
    }
    const Id body = (positive ? end.yes : end.no).block;
    auto& b = f.blocks[body];
    if (body == header || cfg.predecessors[body].size() != 1 || !b.parameters.empty() ||
        b.end.kind != End::jump || b.end.yes.block != header)
        return false;
    auto& from = f.blocks[pred[0] == body ? pred[1] : pred[0]].end;
    Edge& entry = from.yes.block == header ? from.yes : from.no;
    if (entry.block != header || &from == &end) return false;
    const Id counter = h.parameters[0], start = entry.arguments[0];
    const Node& initial = f.nodes[start];
    const Node& step = f.nodes[b.end.yes.arguments[0]];
    const Node& test = f.nodes[testId];
    if (initial.kind != Kind::constant || step.kind != Kind::compute ||
        (step.op != Op::ADD && step.op != Op::SUB))
        return false;
    auto fixed = [&](const Node& n) {
        return (n.inputs[0] == counter && f.nodes[n.inputs[1]].kind == Kind::constant) ||
               (n.inputs[1] == counter && f.nodes[n.inputs[0]].kind == Kind::constant);
    };
    if (!fixed(step) || !fixed(test)) return false;
    auto eval = [&](const Node& n, Word counterValue) {
        auto value = [&](Id id) { return id == counter ? counterValue : f.nodes[id].data; };
        return *adventure::vm::evaluate(n.op, value(n.inputs[0]), value(n.inputs[1]));
    };
    if (bool(eval(test, initial.data)) != positive ||
        bool(eval(test, eval(step, initial.data))) == positive)
        return false;
    for (Id id : b.code)
        for (Id input : f.nodes[id].inputs)
            if (input == testId || input == end.value) return false;
    for (Id id : b.code)
        std::replace(f.nodes[id].inputs.begin(), f.nodes[id].inputs.end(), counter, start);
    entry = {body};
    Edge exit = positive ? std::move(end.no) : std::move(end.yes);
    end = {End::jump, none, std::move(exit)};
    // The body now dominates the final comparison and its old exit. Move
    // literal bounds with it: the step or body can also use these SSA IDs.
    b.code.insert(b.code.begin(), h.code.begin(), first);
    h.code.erase(h.code.begin(), first);
    return true;
}

struct Analysis {
    Function& f;
    CFG cfg;
    std::vector<Fact> facts;
    std::vector<std::pair<Id, Fact>> undo;

    explicit Analysis(Function& fn) : f(fn), cfg(fn), facts(fn.nodes.size()) {}

    Fact infer(const Node& n) const {
        using enum Op;
        if (!integer(n.type)) return {};
        if (n.kind == Kind::constant) return Fact::literal(n.data);
        if (n.kind == Kind::local || n.kind == Kind::global) {
            Fact address;
            address.u = addresses;
            address.tighten();
            return address;
        }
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
        bool changed = false;
        for (Id b : cfg.order)
            if (cfg.predecessors[b].size() == 2)
                changed |= singleTrip(f, cfg, b, true) || singleTrip(f, cfg, b, false);
        if (changed) cfg = CFG(f);
        // Scope edge facts to the dominated subtree. At every join (even
        // duplicate edges) and loop header, block parameters start unknown.
        constexpr auto enter = std::size_t(-1);
        std::vector<std::pair<Id, std::size_t>> stack{{0, enter}};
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
                if (n.kind == Kind::load || n.kind == Kind::store) {
                    Id ptr = n.inputs[0];
                    auto address = facts[ptr];
                    if (!address.u.lo || address.u.hi > addresses.hi) {
                        address.u.intersect(addresses);
                        restrictValue(ptr, address);
                    }
                }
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
        for (Id b : cfg.order)
            changed |= foldInterval(f, cfg, b, true) || foldInterval(f, cfg, b, false);
        return changed;
    }
};
} // namespace

bool simplifyRanges(Function& f) {
    return Analysis(f).run();
}

} // namespace advcc::ir
