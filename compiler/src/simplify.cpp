#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "closed.hpp"
#include "predicate.hpp"
#include "opcodes.hpp"

#include <algorithm>
#include <array>
#include <numeric>
#include <set>
#include <tuple>

namespace advcc::ir {
namespace {

std::size_t count(const Function& f, const std::vector<Id>& order) {
    std::size_t result = order.size();
    for (Id b : order)
        result += f.blocks[b].code.size();
    return result;
}

// A parameter and its argument on EVERY incoming edge are one logical unit.
// Never drop entry parameters, even when unused, since they are part of the ABI.
template <class Remove> void pruneParameters(Function& f, const CFG& cfg, Remove remove) {
    auto prune = [&](Edge& e) {
        if (e.block == none) return;
        const auto& params = f.blocks[e.block].parameters;
        std::size_t kept = 0;
        for (std::size_t i = 0; i < params.size(); ++i)
            if (!remove(params[i])) e.arguments[kept++] = e.arguments[i];
        e.arguments.resize(kept);
    };
    for (Id b : cfg.order) {
        auto& t = f.blocks[b].end;
        prune(t.yes);
        prune(t.no);
    }
    for (Id b : cfg.order) {
        if (!b) continue;
        auto& params = f.blocks[b].parameters;
        std::erase_if(params, remove);
        for (Id i = 0; i < params.size(); ++i)
            f.nodes[params[i]].data = i;
    }
}

bool simplifyBranch(Terminator& t, const std::vector<Node>& nodes) {
    if (t.kind != End::branch) return false;
    const Node& condition = nodes[t.value];
    if (condition.kind != Kind::constant && !(t.yes.block == t.no.block && t.yes.arguments == t.no.arguments))
        return false;
    Edge keep = condition.kind == Kind::constant && !condition.data ? std::move(t.no) : std::move(t.yes);
    t = {End::jump, none, std::move(keep)};
    return true;
}

// Sparse conditional constant propagation. A fact can only grow from unknown
// to a specific bit pattern to varying. Distinct arcs from the same terminator
// can feed different arguments into the same block.
struct Propagation {
    struct Fact {
        enum State { unknown, known, varying } state = unknown;
        Word bits = 0;
    };
    struct Use {
        Id block;
        Id user;       // compute, block parameter, or none for a branch condition
        unsigned edge; // zero for intra-block use, 1/2 for outgoing arms
    };
    Function& f;
    const CFG& cfg;
    std::vector<Fact> facts;
    std::vector<std::vector<Use>> users;
    std::vector<bool> active;
    std::vector<unsigned> edges;
    std::vector<Id> blocks, values;

    Propagation(Function& fn, const CFG& cfg)
        : f(fn), cfg(cfg), facts(f.nodes.size()), users(f.nodes.size()), active(f.blocks.size()),
          edges(f.blocks.size()) {
        for (Id b : cfg.order) {
            const Block& block = f.blocks[b];
            for (Id id : block.code) {
                const Node& n = f.nodes[id];
                if (n.kind == Kind::compute)
                    for (Id input : n.inputs)
                        users[input].push_back({b, id, 0});
            }
            const auto& t = block.end;
            if (t.kind == End::branch) users[t.value].push_back({b, none, 0});
            auto link = [&](const Edge& e, unsigned arm) {
                for (std::size_t i = 0; i < e.arguments.size(); ++i)
                    users[e.arguments[i]].push_back({b, f.blocks[e.block].parameters[i], arm});
            };
            link(t.yes, 1);
            link(t.no, 2);
        }
    }

    void join(Id id, Fact fact) {
        auto& prev = facts[id];
        if (prev.state == Fact::varying || fact.state == Fact::unknown) return;
        if (prev.state == Fact::known) {
            if (fact.state == Fact::known && prev.bits == fact.bits) return;
            fact = {Fact::varying};
        }
        prev = fact;
        values.push_back(id);
    }

    Fact evaluate(Id id) const {
        const auto& n = f.nodes[id];
        if (n.kind == Kind::constant) return {Fact::known, n.data};
        if (n.kind != Kind::compute) return {Fact::varying};
        if (n.op == Op::SEL) {
            const Fact condition = facts[n.inputs[0]];
            if (condition.state == Fact::unknown) return {};
            if (condition.state == Fact::known) return facts[n.inputs[condition.bits ? 1 : 2]];
        }
        std::array<Word, 3> v{};
        for (std::size_t i = 0; i < n.inputs.size(); ++i) {
            const Fact fact = facts[n.inputs[i]];
            if (fact.state != Fact::known) return fact;
            v[i] = fact.bits;
        }
        auto bits = adventure::vm::evaluate(n.op, v[0], v[1], v[2], Index(n.data));
        if (!bits) return {Fact::varying}; // keep the original trapping instruction
        return {Fact::known, *bits};
    }

    void flow(Id b) {
        auto enable = [&](const Edge& e, unsigned arm) {
            if (edges[b] & arm) return;
            edges[b] |= arm;
            if (!active[e.block]) {
                active[e.block] = true;
                blocks.push_back(e.block);
            }
            const auto& params = f.blocks[e.block].parameters;
            for (std::size_t i = 0; i < params.size(); ++i)
                join(params[i], facts[e.arguments[i]]);
        };
        const auto& t = f.blocks[b].end;
        if (t.kind == End::jump) {
            enable(t.yes, 1);
        } else if (t.kind == End::branch) {
            Fact c = facts[t.value];
            if (c.state == Fact::unknown) return;
            if (c.state == Fact::varying || c.bits) enable(t.yes, 1);
            if (c.state == Fact::varying || !c.bits) enable(t.no, 2);
        }
    }

    bool run(bool& edgesChanged) {
        for (Id id : f.blocks[0].parameters)
            join(id, {Fact::varying});
        active[0] = true;
        blocks.push_back(0);
        while (!blocks.empty() || !values.empty()) {
            if (!blocks.empty()) {
                Id b = blocks.back();
                blocks.pop_back();
                for (Id id : f.blocks[b].code)
                    join(id, evaluate(id));
                flow(b);
                continue;
            }
            Id id = values.back();
            values.pop_back();
            for (const auto& use : users[id]) {
                if (!active[use.block]) continue;
                if (use.edge) {
                    if (edges[use.block] & use.edge) join(use.user, facts[id]);
                } else if (use.user == none)
                    flow(use.block);
                else
                    join(use.user, evaluate(use.user));
            }
        }

        bool changed = false, pruned = false;
        auto known = [&](Id id) { return facts[id].state == Fact::known; };
        auto replace = [&](Id id) {
            f.nodes[id] = {Kind::constant, f.nodes[id].type, facts[id].bits};
            changed = true;
        };
        // Keep the same value IDs, turning known block parameters into
        // constants at block entry (including the case of a backedge).
        for (Id b : cfg.order) {
            auto& block = f.blocks[b];
            for (Id id : block.code)
                if (known(id) && f.nodes[id].kind == Kind::compute) replace(id);
            std::vector<Id> constants;
            for (Id id : block.parameters) {
                if (!known(id)) continue;
                replace(id);
                constants.push_back(id);
                pruned = true;
            }
            block.code.insert(block.code.begin(), constants.begin(), constants.end());
        }
        if (pruned) pruneParameters(f, cfg, known);
        for (Id b : cfg.order)
            edgesChanged |= simplifyBranch(f.blocks[b].end, f.nodes);
        return changed || edgesChanged;
    }
};

bool commutative(Op op) {
    using enum Op;
    switch (op) {
    case ADD:
    case MUL:
    case AND:
    case OR:
    case XOR:
    case EQ:
    case NE:
    case SMIN:
    case SMAX:
    case UMIN:
    case UMAX:
    // NaNs from FADD are canonical. FMIN/FMAX use a symmetric tie rule
    // for signed zeros. Preserve FMUL order here so independent products
    // can still feed separate FMAD instructions.
    case FADD:
    case FEQ:
    case FMIN:
    case FMAX:
        return true;
    default:
        return false;
    }
}

struct CodeAddress {
    Id symbol = none;
    Word adjustment = 0;
};

// A converted member pointer adds a signed receiver adjustment in the
// high half. Its low half stays a non-null symbolic code address across
// linking and pruning. Bound work on long chains of casts.
CodeAddress codeAddress(const Function& f, Id id) {
    Word high = 0;
    for (unsigned remaining = 4;; --remaining) {
        const auto& n = f.nodes[id];
        if (n.kind == Kind::function) return {id, high};
        if (!remaining || n.kind != Kind::compute || n.op != Op::ADD || n.type != Type::pointer) return {};
        const auto& delta = f.nodes[n.inputs[1]];
        if (delta.kind != Kind::constant || Index(delta.data) != 0) return {};
        high += delta.data;
        id = n.inputs[0];
    }
}

// A stored bool is 0 or 1, whereas a VM comparison returns 0 or all
// ones. Recognize the former only from operations that guarantee it.
bool normalizedBit(const Function& f, Id id) {
    const auto& n = f.nodes[id];
    if (n.kind != Kind::compute) return false;
    if (n.op == Op::BFE) return adventure::vm::fieldWidth(Index(n.data)) == 1;
    if (n.op == Op::NEG) return fullMask(f.nodes[n.inputs[0]].op);
    if (n.op != Op::AND && n.op != Op::SHR) return false;
    const auto& right = f.nodes[n.inputs[1]];
    return right.kind == Kind::constant &&
           (n.op == Op::AND ? right.data == 1 : (right.data & 63) == 63);
}

// Return the equivalent value, if any. Results such as comparison masks
// must retain their exact IR type. No real-number identities on FP operands:
// even x + 0.0 can alter signed zero or the payload of a NaN.
Id algebra(const Module& m, Function& f, Id id) {
    using enum Op;
    Node& n = f.nodes[id];
    auto& args = n.inputs;
    auto constant = [&](Id v) { return f.nodes[v].kind == Kind::constant; };
    if (commutative(n.op)) {
        bool a = constant(args[0]), b = constant(args[1]);
        if ((a && !b) || (a == b && args[0] > args[1])) std::swap(args[0], args[1]);
    }
    const Id x = args[0];
    auto use = [&](Id v) { return f.nodes[v].type == n.type ? v : id; };
    auto literal = [&](Word bits) {
        n = {Kind::constant, n.type, bits};
        return id;
    };
    if (n.op == MOV) return use(x);
    if (n.op == NEG && f.nodes[x].op == NE) {
        const auto& test = f.nodes[x].inputs;
        if (constant(test[1]) && !f.nodes[test[1]].data && normalizedBit(f, test[0])) {
            n.op = MOV;
            args[0] = test[0];
            return use(test[0]);
        }
    }
    if ((n.op == NOT || n.op == NEG || n.op == FNEG) && f.nodes[x].op == n.op)
        return use(f.nodes[x].inputs[0]);
    if (n.op == NOT && f.nodes[x].kind == Kind::compute) {
        if (auto inverse = inverseComparison(f.nodes[x].op); inverse != NOP) {
            n.op = inverse;
            args = f.nodes[x].inputs;
            if (inverse != EQ && inverse != NE) std::swap(args[0], args[1]);
            return id;
        }
    }
    // Array lowering uses an integer multiply-add for arbitrary element widths.
    // A unit stride or zero subscript exposes a plain address to the backend.
    if (n.op == IMAD) {
        for (unsigned i : {0u, 1u}) {
            if (!constant(args[i])) continue;
            if (!f.nodes[args[i]].data) {
                const Id base = args[2];
                n.op = MOV;
                args = {base};
                return use(base);
            }
            if (f.nodes[args[i]].data == 1) {
                n.op = ADD;
                args.erase(args.begin() + i);
                return id;
            }
        }
    }
    if (n.op == IADD3) {
        for (auto it = args.begin(); it != args.end(); ++it) {
            if (!constant(*it) || f.nodes[*it].data) continue;
            n.op = ADD;
            args.erase(it);
            return id;
        }
    }
    if (n.op == SEL) {
        if (constant(x)) return use(args[f.nodes[x].data ? 1 : 2]);
        if (codeAddress(f, x).symbol != none) return use(args[1]);
        if (args[1] == args[2]) return use(args[1]);
        // Comparisons on integers can only tie on identical bits. Keep
        // floating selections bit-exact for signed zeros and NaNs.
        const auto& condition = f.nodes[x];
        const bool sign = condition.op == SLT || condition.op == SLE;
        if (condition.kind == Kind::compute && (sign || condition.op == ULT || condition.op == ULE)) {
            const bool minimum = condition.inputs[0] == args[1] && condition.inputs[1] == args[2];
            const bool maximum = condition.inputs[0] == args[2] && condition.inputs[1] == args[1];
            if (minimum || maximum) {
                n.op = sign ? (minimum ? SMIN : SMAX) : (minimum ? UMIN : UMAX);
                args.erase(args.begin());
                return id;
            }
        }
        // A comparison yields a full-word mask. Preserve the value type
        // when turning the true arm into a bitwise conditional increment.
        if (condition.kind == Kind::compute && fullMask(condition.op) &&
            constant(args[2]) && !f.nodes[args[2]].data) {
            if (constant(args[1]) && f.nodes[args[1]].data == 1) {
                n.op = NEG;
                args.resize(1);
            } else {
                n.op = AND;
                args.resize(2);
            }
            return id;
        }
        // SEL directly tests a word for nonzero. Keep both eager arms,
        // including their address checks and any prior effects.
        if (condition.kind == Kind::compute && (condition.op == EQ || condition.op == NE) &&
            constant(condition.inputs[1]) && !f.nodes[condition.inputs[1]].data) {
            args[0] = condition.inputs[0];
            if (condition.op == EQ) std::swap(args[1], args[2]);
        }
    }
    if (args.size() != 2) return id;
    const Id y = args[1];
    constexpr Word all = ~Word(0);
    if (x == y) {
        switch (n.op) {
        case SUB:
        case XOR:
        case NE:
        case SLT:
        case ULT:
            return literal(0);
        case EQ:
        case SLE:
        case ULE:
            return literal(all);
        case AND:
        case OR:
        case SMIN:
        case SMAX:
        case UMIN:
        case UMAX:
            return use(x);
        default:
            break;
        }
    }
    // Word arithmetic wraps, including NEG of the most negative integer.
    // This also folds c += (a < b), where NEG normalizes a mask to 0/1.
    if (n.op == ADD || n.op == SUB) {
        auto negated = [&](Id value) {
            // An unsigned accumulator can require an intervening signed
            // to unsigned conversion. MOV preserves every bit.
            if (f.nodes[value].op == MOV) value = f.nodes[value].inputs[0];
            const auto& v = f.nodes[value];
            return v.op == NEG ? v.inputs[0] : none;
        };
        if (auto b = negated(y); b != none) {
            n.op = n.op == ADD ? SUB : ADD;
            args[1] = b;
            return id;
        }
        if (auto a = negated(x); a != none && n.op == ADD) {
            n.op = SUB;
            args = {y, a};
            return id;
        }
    }
    if (!constant(y)) return id;
    const Word rhs = f.nodes[y].data;
    if (const auto p = codeAddress(f, x); p.symbol != none) {
        if (n.op == AND && rhs == none) return use(p.symbol);
        if ((n.op == SHR || n.op == SAR) && (rhs & 63) >= 32)
            return literal(*adventure::vm::evaluate(n.op, p.adjustment, rhs));
        if ((n.op == EQ || n.op == NE) && !rhs) return literal(n.op == NE ? all : 0);
    }
    // A fixed field address can use a direct global operand. Preserve
    // the load itself and never infer a value from initial memory.
    if (n.op == ADD && n.type == Type::pointer && f.nodes[x].kind == Kind::global &&
        rhs <= m.globals.size() - f.nodes[x].data) {
        n = {Kind::global, Type::pointer, f.nodes[x].data + rhs};
        return id;
    }
    switch (n.op) {
    case ADD:
    case SUB:
    case OR:
    case XOR:
        if (!rhs) return use(x);
        if (n.op == OR && rhs == all) return literal(all);
        break;
    case AND:
        if (rhs == all) return use(x);
        if (!rhs) return literal(0);
        break;
    case MUL:
    case UDIV:
    case SDIV:
        if (rhs == 1) return use(x);
        if (n.op == MUL && !rhs) return literal(0);
        break;
    case UREM:
    case SREM:
        if (rhs == 1) return literal(0);
        break;
    case SHL:
    case SHR:
    case SAR:
        if (!(rhs & 63)) return use(x);
        break;
    default:
        break;
    }
    return id;
}

// Only values on the current dominator path are available. Trapping
// arithmetic can be reused after an identical operation succeeded. Loads
// depend on mutable memory and must not participate in this table.
bool numberValues(const Module& m, Function& f, const CFG& cfg, bool& edgesChanged) {
    std::vector<Id> replace(f.nodes.size());
    std::iota(replace.begin(), replace.end(), Id{0});
    std::vector<Id> incoming(f.nodes.size(), none);
    auto note = [&](const Edge& e) {
        for (std::size_t i = 0; i < e.arguments.size(); ++i) {
            Id p = f.blocks[e.block].parameters[i], v = e.arguments[i];
            if (p == v) continue;
            if (incoming[p] == none)
                incoming[p] = v;
            else if (incoming[p] != v)
                incoming[p] = p; // multiple non-self values
        }
    };
    for (Id b : cfg.order) {
        note(f.blocks[b].end.yes);
        note(f.blocks[b].end.no);
    }

    auto key = [&](Id id) {
        const auto& n = f.nodes[id];
        return std::tie(n.kind, n.type, n.op, n.data, n.inputs);
    };
    auto less = [&](Id a, Id b) { return key(a) < key(b); };
    std::set<Id, decltype(less)> available(less);
    std::vector<Id> inserted;
    struct Visit {
        Id block;
        std::size_t restore;
    };
    constexpr auto enter = std::size_t(-1);
    std::vector<Visit> stack{{0, enter}};
    bool changed = false;
    while (!stack.empty()) {
        auto [b, restore] = stack.back();
        stack.pop_back();
        if (restore != enter) {
            while (inserted.size() > restore) {
                available.erase(inserted.back());
                inserted.pop_back();
            }
            continue;
        }
        stack.push_back({b, inserted.size()});
        for (Id child : cfg.children[b])
            stack.push_back({child, enter});
        auto& block = f.blocks[b];
        for (Id p : block.parameters) {
            if (incoming[p] != none && incoming[p] != p) {
                replace[p] = replace[incoming[p]];
                changed = true;
            }
        }
        auto out = block.code.begin();
        for (Id id : block.code) {
            Node& n = f.nodes[id];
            for (auto& v : n.inputs)
                v = replace[v];
            if (n.kind == Kind::compute) {
                auto op = n.op;
                const Id condition = op == Op::SEL ? n.inputs[0] : none;
                replace[id] = algebra(m, f, id);
                // A direct nonzero test can change SEL's inputs without
                // deleting its comparison, which may have other users.
                if (n.kind == Kind::constant || n.op != op ||
                    (op == Op::SEL && condition != n.inputs[0]))
                    changed = true;
            }
            const bool reusable = n.kind == Kind::constant || n.kind == Kind::compute ||
                                  n.kind == Kind::global || n.kind == Kind::local || n.kind == Kind::function;
            if (reusable && replace[id] == id) {
                auto [it, fresh] = available.insert(id);
                if (fresh)
                    inserted.push_back(id);
                else
                    replace[id] = *it;
            }
            if (replace[id] == id)
                *out++ = id;
            else
                changed = true;
        }
        block.code.erase(out, block.code.end());
        auto& t = block.end;
        if (t.value != none) t.value = replace[t.value];
        for (auto& v : t.yes.arguments)
            v = replace[v];
        for (auto& v : t.no.arguments)
            v = replace[v];
        edgesChanged |= simplifyBranch(t, f.nodes);
    }
    return changed || edgesChanged;
}

bool necessary(const Module&, const Function& f, const Node& n) {
    switch (n.kind) {
    case Kind::call:
    case Kind::callIndirect:
    case Kind::store:
        return true;
    case Kind::load: {
        auto kind = f.nodes[n.inputs[0]].kind;
        return kind != Kind::local && kind != Kind::global;
    }
    case Kind::system:
        return true;
    case Kind::compute:
        if (integerDivision(n.op)) {
            const auto& rhs = f.nodes[n.inputs[1]];
            return rhs.kind != Kind::constant || !rhs.data;
        }
        return mayFault(n.op);
    default:
        return false;
    }
}

// Mark from effects and exits, following argument edges only for live
// parameters. This removes otherwise self-sustaining cycles of unused phis.
bool eliminateDead(const Module& m, Function& f, const CFG& cfg) {
    std::vector<std::vector<Id>> incoming(f.nodes.size());
    std::vector<bool> live(f.nodes.size());
    std::vector<Id> work;
    auto mark = [&](Id id) {
        if (id == none || live[id]) return;
        live[id] = true;
        work.push_back(id);
    };
    auto edge = [&](const Edge& e) {
        for (std::size_t i = 0; i < e.arguments.size(); ++i)
            incoming[f.blocks[e.block].parameters[i]].push_back(e.arguments[i]);
    };
    for (Id b : cfg.order) {
        const auto& block = f.blocks[b];
        for (Id id : block.code)
            if (necessary(m, f, f.nodes[id])) mark(id);
        mark(block.end.value);
        edge(block.end.yes);
        edge(block.end.no);
    }
    while (!work.empty()) {
        Id id = work.back();
        work.pop_back();
        for (Id input : f.nodes[id].inputs)
            mark(input);
        for (Id arg : incoming[id])
            mark(arg);
    }

    bool changed = false;
    for (Id b : cfg.order) {
        auto& block = f.blocks[b];
        changed |= std::erase_if(block.code, [&](Id id) { return !live[id]; }) != 0;
        if (b)
            for (Id id : block.parameters)
                changed |= !live[id];
    }
    if (changed) pruneParameters(f, cfg, [&](Id id) { return !live[id]; });
    return changed;
}
} // namespace

std::size_t size(const Function& fn) {
    return count(fn, reachableOrder(fn));
}

void detail::simplifyFunction(const Module& m, Function& f, std::vector<PassReport>& reports) {
    CFG cfg(f);
    auto run = [&](const char* name, auto pass) {
        const auto before = count(f, cfg.order);
        bool edgesChanged = false;
        if (!pass(edgesChanged)) return false;
        // Replacing a value, pruning a parameter or deleting an instruction
        // keeps all predecessor and dominance information intact.
        if (edgesChanged) cfg = CFG(f);
        reports.push_back({f.name, name, before, count(f, cfg.order)});
        return true;
    };
    // A constant branch can expose new identities, and vice versa. Bound
    // iteration rather than insisting on a fixed point for generated code.
    for (int round = 0; round < 4; ++round) {
        bool changed = run("sccp", [&](bool& edges) { return Propagation(f, cfg).run(edges); });
        changed |= run("gvn", [&](bool& edges) { return numberValues(m, f, cfg, edges); });
        changed |= run("dce", [&](bool&) { return eliminateDead(m, f, cfg); });
        if (!changed) break;
    }
}

void simplify(Module& m, std::vector<PassReport>& reports) {
    for (auto& f : m.functions)
        detail::simplifyFunction(m, f, reports);
}
} // namespace advcc::ir
