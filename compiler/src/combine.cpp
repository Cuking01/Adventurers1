#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "opcodes.hpp"
#include "predicate.hpp"

#include <algorithm>
#include <array>
#include <bit>

namespace advcc::ir {
namespace {

struct Uses {
    std::vector<std::size_t> count;
    std::vector<Id> owner;

    Uses(const Function& f, const CFG& cfg) : count(f.nodes.size()), owner(f.nodes.size(), none) {
        for (Id b : cfg.order) {
            const Block& block = f.blocks[b];
            for (Id id : block.code) {
                owner[id] = b;
                for (Id input : f.nodes[id].inputs)
                    ++count[input];
            }
            if (block.end.value != none) ++count[block.end.value];
            for (const Edge* edge : {&block.end.yes, &block.end.no})
                for (Id arg : edge->arguments)
                    ++count[arg];
        }
    }

    // Never sink a computation from a preheader into a loop or duplicate
    // work when a producer supplies two or more operands.
    bool canFold(Id producer, Id user) const {
        return count[producer] == 1 && owner[producer] == owner[user];
    }
};

// (predicate ? 1 : 0) * k and a left shift by a constant both select a
// weight with a full-word comparison mask. Expose the AND before looking
// for an IMAD or a larger boolean tree. Never change a shared literal.
bool exposeWeight(Function& f, const Uses& uses, Id id, std::vector<bool>& erase) {
    auto& n = f.nodes[id];
    if (n.op == Op::MOV) {
        const Id input = n.inputs.front();
        const auto& in = f.nodes[input];
        if (!uses.canFold(input, id) || (in.op != Op::AND && in.op != Op::NEG) ||
            !fullMask(f.nodes[in.inputs[0]].op))
            return false;
        // A bool shift is often converted from signed to unsigned.
        n.op = in.op;
        n.inputs = in.inputs;
        erase[input] = true;
        return true;
    }
    if (n.op != Op::SHL && n.op != Op::MUL) return false;
    for (int i : {0, 1}) {
        Id input = n.inputs[i], weight = n.inputs[1 - i];
        auto& neg = f.nodes[input];
        if (neg.op != Op::NEG || !uses.canFold(input, id)) continue;
        const Id mask = neg.inputs.front();
        if (!fullMask(f.nodes[mask].op)) continue;
        if (n.op == Op::SHL) {
            if (i || f.nodes[weight].kind != Kind::constant) return false;
            neg = {Kind::constant, Type::u64, Word(1) << (f.nodes[weight].data & 63)};
            weight = input;
        } else
            erase[input] = true;
        n.op = Op::AND;
        n.inputs = {mask, weight};
        return true;
    }
    return false;
}

void combineSum(Function& f, const Uses& uses, Id id, std::vector<bool>& erase) {
    Node& sum = f.nodes[id];
    auto tryChild = [&](Op child, Op fused) {
        for (unsigned i = 0; i < 2; ++i) {
            Id input = sum.inputs[i];
            const auto& n = f.nodes[input];
            if (n.op != child || !uses.canFold(input, id)) continue;
            sum.inputs = {n.inputs[0], n.inputs[1], sum.inputs[1 - i]};
            sum.op = fused;
            erase[input] = true;
            return true;
        }
        return false;
    };
    if (sum.op == Op::ADD) {
        // Both operations wrap modulo 2^64.
        if (!tryChild(Op::MUL, Op::IMAD)) tryChild(Op::ADD, Op::IADD3);
    } else {
        // VM FMAD is explicitly *two* binary64 operations, with contraction
        // disabled. FADD is commutative even for signed zeros; NaN results
        // are canonical. Do not reassociate FADD or combine through FNEG.
        tryChild(Op::FMUL, Op::FMAD);
    }
}

struct Displacement {
    Id base = none;
    Id literal = none;
    Word amount = 0;
};

Displacement displacement(const Function& f, Id id) {
    const auto& n = f.nodes[id];
    if (n.op != Op::ADD && n.op != Op::SUB) return {};
    auto base = n.inputs[0], literal = n.inputs[1];
    if (n.op == Op::ADD && f.nodes[literal].kind != Kind::constant) std::swap(base, literal);
    if (f.nodes[literal].kind != Kind::constant) return {};
    const Word value = f.nodes[literal].data;
    return {base, literal, n.op == Op::ADD ? value : -value};
}

// Collapse constant offsets before forming IADD3. A frame or global
// address with one offset can often be used directly by the backend.
// Walk only through single-use nodes, preserving subtraction order.
bool combineDisplacements(Function& f, const Uses& uses, Id id, std::vector<bool>& erase) {
    auto [base, literal, total] = displacement(f, id);
    if (base == none || !uses.canFold(base, id)) return false;
    auto next = displacement(f, base);
    if (next.base == none) return false;
    const Id slot = base;
    // Dead literals between a producer and a bitcast block coalescing.
    if (uses.canFold(literal, id)) erase[literal] = true;
    do {
        if (uses.canFold(next.literal, id)) erase[next.literal] = true;
        erase[base] = true;
        total += next.amount;
        base = next.base;
        if (!uses.canFold(base, id)) break;
        next = displacement(f, base);
    } while (next.base != none);

    auto& sum = f.nodes[id];
    if (total) {
        erase[slot] = false;
        f.nodes[slot] = {Kind::constant, Type::u64, total};
        sum.op = Op::ADD;
        sum.inputs = {base, slot};
    } else {
        sum.op = Op::MOV;
        sum.inputs = {base};
    }
    return true;
}

// &array[row][column] can use IMAD(row, stride, &array[0][column]).
// Keep the global/local base symbolic until lowering. The offset literal
// may follow the inner ADD or have unrelated uses, so use the original
// MUL's position to hold its signed displacement.
bool combineIndexedAddress(Function& f, const Uses& uses, Id id, std::vector<bool>& erase) {
    auto& sum = f.nodes[id];
    if (sum.type != Type::pointer) return false;
    const auto offset = displacement(f, id);
    if (offset.base == none || !uses.canFold(offset.base, id)) return false;
    auto& inner = f.nodes[offset.base];
    if (inner.op != Op::ADD) return false;
    auto object = inner.inputs[0], index = inner.inputs[1];
    if (f.nodes[index].op != Op::MUL) std::swap(object, index);
    const auto kind = f.nodes[object].kind;
    if (kind != Kind::global && kind != Kind::local) return false;
    auto& scale = f.nodes[index];
    if (scale.op != Op::MUL || !uses.canFold(index, id)) return false;
    sum.op = Op::IMAD;
    sum.inputs = {scale.inputs[0], scale.inputs[1], offset.base};
    scale = {Kind::constant, Type::u64, offset.amount};
    inner.type = Type::pointer;
    inner.inputs = {object, index};
    if (uses.canFold(offset.literal, id)) erase[offset.literal] = true;
    return true;
}

// Materialize a new immediate in the absorbed node. The original literal
// can have other uses (even in other blocks) and must not be changed.
bool combineOffset(Function& f, const Uses& uses, Id id) {
    auto& sum = f.nodes[id];
    // Keep address adjustments visible to the backend. Opposite base
    // adjustments can cancel there and make indirect accesses direct.
    if (sum.type == Type::pointer) return false;
    const bool sub = sum.op == Op::SUB;
    for (unsigned i = 0; i < 2; ++i) {
        const auto input = sum.inputs[i], other = sum.inputs[1 - i];
        if (!uses.canFold(input, id)) continue;
        auto& n = f.nodes[input];
        // A comparison folded late can leave (x*y) - (-1), or an
        // analogous three-term sum. Restore the fused immediate form.
        if (sub && i == 0 && (n.op == Op::ADD || n.op == Op::MUL) &&
            f.nodes[other].kind == Kind::constant) {
            sum.op = n.op == Op::ADD ? Op::IADD3 : Op::IMAD;
            sum.inputs = {n.inputs[0], n.inputs[1], input};
            n = {Kind::constant, f.nodes[other].type, -f.nodes[other].data};
            return true;
        }
        if (n.op != Op::AND || (sub && !i)) continue;
        auto mask = n.inputs[0], bits = n.inputs[1];
        if (!fullMask(f.nodes[mask].op)) std::swap(mask, bits);
        if (!fullMask(f.nodes[mask].op) || f.nodes[bits].kind != Kind::constant) continue;
        // A full comparison mask is 0 or -1. Accumulating a conditional
        // constant needs no separate AND, even when that constant is INT_MIN.
        const auto amount = f.nodes[bits].data;
        n = {Kind::constant, n.type, sub ? amount : -amount};
        sum.op = Op::IMAD;
        sum.inputs = {mask, input, other};
        return true;
    }
    return false;
}

// (x +/- bias) * scale = x * scale +/- bias * scale modulo 2^64.
// Reuse the old single-use offset node for the folded immediate. This
// saves a VM instruction even when the IR node count remains unchanged.
bool combineScale(Function& f, const Uses& uses, Id id) {
    auto& mul = f.nodes[id];
    auto scaled = mul.inputs[0], factor = mul.inputs[1];
    if (f.nodes[factor].kind != Kind::constant) std::swap(scaled, factor);
    if (f.nodes[factor].kind != Kind::constant || !uses.canFold(scaled, id)) return false;
    const auto offset = displacement(f, scaled);
    if (offset.base == none) return false;
    const Word product = offset.amount * f.nodes[factor].data;
    f.nodes[scaled] = {Kind::constant, f.nodes[scaled].type, product};
    mul.op = Op::IMAD;
    mul.inputs = {offset.base, factor, scaled};
    return true;
}

// VM shifts already mask their count to six bits. Keep the original
// computation of the count, including any observable faults.
void combineShift(Function& f, const Uses& uses, Id id, std::vector<bool>& erase) {
    auto& amount = f.nodes[id].inputs[1];
    const auto& mask = f.nodes[amount];
    if (mask.op != Op::AND || !uses.canFold(amount, id)) return;
    for (unsigned j = 0; j < 2; ++j) {
        const auto& bits = f.nodes[mask.inputs[j]];
        if (bits.kind != Kind::constant || (bits.data & 63) != 63) continue;
        erase[amount] = true;
        amount = mask.inputs[1 - j];
        return;
    }
}

// Recognize packed operations before flattening boolean trees into LOP3.
// Only erase independent, single-use producers in the same block. Sources
// (including loads with observable faults) remain in their original order.
struct BitMatch {
    Function& f;
    const Uses& uses;
    Id id;
    std::vector<bool>& erase;

    bool producer(Id v, Op op) const {
        return f.nodes[v].op == op && uses.canFold(v, id);
    }

    bool literal(Id v, Word bits) const {
        return f.nodes[v].kind == Kind::constant && f.nodes[v].data == bits;
    }

    // Find the non-constant operand of an AND and return its mask.
    Id masked(Id v, Word& mask) const {
        if (!producer(v, Op::AND)) return none;
        const auto& args = f.nodes[v].inputs;
        for (int i : {0, 1}) {
            const auto& n = f.nodes[args[i]];
            if (n.kind != Kind::constant) continue;
            mask = n.data;
            return args[1 - i];
        }
        return none;
    }

    bool shift(Id v, Op op, Index amount) const {
        if (!producer(v, op)) return false;
        const auto& n = f.nodes[f.nodes[v].inputs[1]];
        return n.kind == Kind::constant && (n.data & 63) == amount;
    }

    void replace(Op op, std::vector<Id> args, Index control = 0) {
        auto& node = f.nodes[id];
        node.op = op;
        node.inputs = std::move(args);
        node.data = control;
    }

    // x and -x have identical low bits. In a one-bit field no
    // normalization of a comparison mask to 0/1 is necessary.
    Id lowBit(Id value) {
        while (producer(value, Op::MOV) || producer(value, Op::NEG)) {
            erase[value] = true;
            value = f.nodes[value].inputs[0];
        }
        return value;
    }

    // (old & ~mask) | ((value << pos) & mask), also accepting a mask
    // applied before the left shift. The field must be contiguous.
    bool insert(Id keep, Id put) {
        Word clear;
        Id old = masked(keep, clear);
        if (old == none || !clear || !~clear) return false;
        const Word mask = ~clear;
        const Index pos = std::countr_zero(mask);
        const Word low = mask >> pos;
        if (low & (low + 1)) return false;
        const Index width = std::bit_width(low);
        Word bits;
        Id value = masked(put, bits);
        if (value != none && bits == mask) {
            // All bits of a comparison mask are identical. Inserting its
            // low bits sets or clears the entire field at any position.
            if (pos && !fullMask(f.nodes[value].op)) {
                if (!shift(value, Op::SHL, pos)) return false;
                erase[value] = true;
                value = f.nodes[value].inputs[0];
            }
        } else {
            if (!pos || !shift(put, Op::SHL, pos)) return false;
            value = f.nodes[put].inputs[0];
            Id raw = masked(value, bits);
            if (raw != none && bits == low) {
                erase[value] = true;
                value = raw;
            } else if (pos + width != 64)
                return false;
        }
        erase[keep] = erase[put] = true;
        if (width == 1) value = lowBit(value);
        replace(Op::BFI, {old, value}, adventure::vm::bitField(pos, width));
        return true;
    }

    bool extract(Id v, Id mask) {
        const auto& bits = f.nodes[mask];
        if (bits.kind != Kind::constant || !bits.data || (bits.data & (bits.data + 1))) return false;
        if (!producer(v, Op::SHR) && !producer(v, Op::SAR)) return false;
        const auto& args = f.nodes[v].inputs;
        const auto& shift = f.nodes[args[1]];
        if (shift.kind != Kind::constant) return false;
        const Index pos = shift.data & 63, width = std::bit_width(bits.data);
        if (pos + width > 64) return false;
        erase[v] = true;
        replace(Op::BFE, {args[0]}, adventure::vm::bitField(pos, width));
        return true;
    }

    bool signedExtract(Id left, Id amount) {
        if (!producer(left, Op::SHL)) return false;
        const auto& args = f.nodes[left].inputs;
        const auto& a = f.nodes[args[1]];
        const auto& b = f.nodes[amount];
        if (a.kind != Kind::constant || b.kind != Kind::constant) return false;
        const Index l = a.data & 63, r = b.data & 63;
        if (l > r) return false;
        erase[left] = true;
        replace(Op::SBFE, {args[0]}, adventure::vm::bitField(r - l, 64 - r));
        return true;
    }

    struct Half {
        Id source = none, inner = none;
        Index width = 0;
        bool left = false;
    };

    // One side of a swap of adjacent groups. The mask may precede or
    // follow the shift. A 32-place shift already discards the other half.
    Half swapHalf(Id arm) const {
        Word bits = 0;
        Id v = masked(arm, bits);
        bool after = v != none;
        if (!after) v = arm;
        bool left = producer(v, Op::SHL);
        if (!left && !producer(v, Op::SHR)) return {};
        const auto& args = f.nodes[v].inputs;
        const auto& amount = f.nodes[args[1]];
        Index width = amount.data & 63;
        if (amount.kind != Kind::constant || !std::has_single_bit(width)) return {};
        Id inner = v, source = args[0];
        if (!after) {
            Id raw = masked(source, bits);
            if (raw == none)
                return width == 32 ? Half{source, arm, width, left} : Half{};
            inner = source;
            source = raw;
        }
        Word low = ~Word{0} / ((Word{1} << width) + 1);
        if (bits != (left == after ? ~low : low)) return {};
        return {source, inner, width, left};
    }

    bool permutation() {
        Index control = 0;
        Id root = id;
        while (f.nodes[root].op == Op::OR || f.nodes[root].op == Op::XOR) {
            const auto& inputs = f.nodes[root].inputs;
            auto a = swapHalf(inputs[0]);
            if (a.source == none) break;
            auto b = swapHalf(inputs[1]);
            if (a.source != b.source || a.width != b.width || a.left == b.left) break;
            // These arms have disjoint bits. Each exchange XORs the bit
            // index with its width, so repeated stages cancel exactly.
            erase[inputs[0]] = erase[inputs[1]] = erase[a.inner] = erase[b.inner] = true;
            if (root != id) erase[root] = true;
            control ^= a.width;
            root = a.source;
            // Both users of the preceding stage have just been consumed.
            // Preserve an intermediate result used anywhere else.
            if (uses.count[root] != 2 || uses.owner[root] != uses.owner[id]) break;
        }
        if (root == id) return false;
        replace(control ? Op::GREV : Op::MOV, {root}, control);
        return true;
    }

    // Shifts and rotations use counts modulo 64. Only OR is also valid
    // when both shifts are zero. Do not fuse a variable-count XOR or ADD.
    bool rotate(Id left, Id right) {
        if (!producer(left, Op::SHL) || !producer(right, Op::SHR)) return false;
        const auto& a = f.nodes[left].inputs;
        const auto& b = f.nodes[right].inputs;
        if (a[0] != b[0]) return false;
        const auto& l = f.nodes[a[1]];
        const auto& r = f.nodes[b[1]];
        auto opposite = [&](Id amount, Id other) {
            const auto& n = f.nodes[amount];
            if (producer(amount, Op::NEG)) return n.inputs[0] == other;
            if (!producer(amount, Op::SUB) || n.inputs[1] != other) return false;
            const auto& bias = f.nodes[n.inputs[0]];
            return bias.kind == Kind::constant && !(bias.data & 63);
        };
        bool reverse = false;
        if (l.kind == Kind::constant && r.kind == Kind::constant) {
            if ((l.data + r.data) & 63) return false;
        } else if (opposite(b[1], a[1])) {
            erase[b[1]] = true;
        } else if (opposite(a[1], b[1])) {
            erase[a[1]] = true;
            reverse = true;
        } else
            return false;
        erase[left] = erase[right] = true;
        replace(reverse ? Op::ROTR : Op::ROTL, {a[0], reverse ? b[1] : a[1]});
        return true;
    }

    bool mutate(Op op, Id value, Id flag) {
        if (op == Op::AND) {
            if (producer(flag, Op::NEG) && f.nodes[flag].inputs[0] == value) {
                erase[flag] = true;
                replace(Op::BLSI, {value});
                return true;
            }
            if (producer(flag, Op::SUB) || producer(flag, Op::ADD)) {
                const auto& n = f.nodes[flag];
                if (n.inputs[0] == value && literal(n.inputs[1], n.op == Op::SUB ? 1 : ~Word{0})) {
                    erase[flag] = true;
                    replace(Op::BLSR, {value});
                    return true;
                }
            }
            if (!producer(flag, Op::NOT)) return false;
        }
        const Id bit = op == Op::AND ? f.nodes[flag].inputs[0] : flag;
        if (!producer(bit, Op::SHL) || !literal(f.nodes[bit].inputs[0], 1)) return false;
        erase[flag] = erase[bit] = true;
        replace(op == Op::AND ? Op::BCLR : op == Op::OR ? Op::BSET : Op::BTOG,
                {value, f.nodes[bit].inputs[1]});
        return true;
    }

    bool test(Id expr, Id zero) {
        if (!literal(zero, 0) || !producer(expr, Op::AND)) return false;
        const auto& args = f.nodes[expr].inputs;
        for (int i : {0, 1}) {
            const Id flag = args[i], x = args[1 - i];
            if (producer(flag, Op::SHL) && literal(f.nodes[flag].inputs[0], 1)) {
                erase[expr] = erase[flag] = true;
                replace(Op::BTEST, {x, f.nodes[flag].inputs[1]});
                return true;
            }
            if (literal(flag, 1) && (producer(x, Op::SHR) || producer(x, Op::SAR))) {
                erase[expr] = erase[x] = true;
                replace(Op::BTEST, f.nodes[x].inputs);
                return true;
            }
        }
        return false;
    }

    bool match(Op op) {
        const auto& args = f.nodes[id].inputs;
        if (args.size() != 2) return false;
        const Id a = args[0], b = args[1];
        if (op == Op::BFI && adventure::vm::fieldWidth(Index(f.nodes[id].data)) == 1) {
            f.nodes[id].inputs[1] = lowBit(b);
            return f.nodes[id].inputs[1] != b;
        }
        if (op == Op::SAR) return signedExtract(a, b);
        if (op == Op::NE) return test(a, b) || test(b, a);
        if (op == Op::AND) {
            if (extract(a, b) || extract(b, a)) return true;
        } else if (op == Op::OR || op == Op::XOR) {
            if (permutation()) return true;
            if (op == Op::OR && (rotate(a, b) || rotate(b, a))) return true;
            if (insert(a, b) || insert(b, a)) return true;
        } else
            return false;
        return mutate(op, a, b) || mutate(op, b, a);
    }
};

// A shared product is normally retained. Two neighboring sums can both
// absorb it for one less VM instruction. Skip single-use loads because
// their value can otherwise be folded into the product by the backend.
void combinePair(Function& f, const Uses& uses, const Block& block, std::vector<bool>& erase) {
    Id product = none, first = none;
    for (Id id : block.code) {
        const Node& n = f.nodes[id];
        if (erase[id] || n.kind == Kind::constant || n.kind == Kind::global || n.kind == Kind::function)
            continue;
        if (product != none && uses.count[product] == 2) {
            const auto& p = f.nodes[product];
            const bool fp = p.op == Op::FMUL;
            auto sum = [&](const Node& s) {
                return s.op == (fp ? Op::FADD : Op::ADD) &&
                       (s.inputs[0] == product || s.inputs[1] == product);
            };
            auto memory = [&](Id input) {
                return f.nodes[input].kind == Kind::load && uses.count[input] == 1;
            };
            if ((fp || p.op == Op::MUL) && sum(f.nodes[first]) && sum(n) && !memory(p.inputs[0]) &&
                !memory(p.inputs[1])) {
                for (Id dest : {first, id}) {
                    auto& s = f.nodes[dest];
                    Id extra = s.inputs[0] == product ? s.inputs[1] : s.inputs[0];
                    s.inputs = {p.inputs[0], p.inputs[1], extra};
                    s.op = fp ? Op::FMAD : Op::IMAD;
                }
                erase[product] = true;
            }
        }
        product = first;
        first = id;
    }
}

bool bitwise(Op op) {
    return op == Op::AND || op == Op::OR || op == Op::XOR || op == Op::NOT;
}

// Evaluate a bounded tree symbolically on all eight possible input triples.
// A repeated leaf gets the same column. Indexing is 4*x + 2*y + z.
struct Table {
    static constexpr unsigned maxGates = 6;
    static constexpr unsigned column[] = {0xf0, 0xcc, 0xaa};
    std::array<Id, 3> leaves{none, none, none};
    std::array<Id, maxGates> gates{};
    unsigned count = 0;
    bool fits = true;

    unsigned visit(const Function& f, const Uses& uses, Id root, Id id, unsigned limit) {
        const auto& n = f.nodes[id];
        if (count == limit || !bitwise(n.op) || (id != root && !uses.canFold(id, root))) {
            for (unsigned i = 0; i < leaves.size(); ++i) {
                if (leaves[i] == none) leaves[i] = id;
                if (leaves[i] == id) return column[i];
            }
            fits = false;
            return 0;
        }
        gates[count++] = id;
        const unsigned a = visit(f, uses, root, n.inputs[0], limit);
        if (n.op == Op::NOT) return a ^ 0xff;
        const unsigned b = visit(f, uses, root, n.inputs[1], limit);
        if (n.op == Op::AND) return a & b;
        if (n.op == Op::OR) return a | b;
        return a ^ b;
    }

    bool select(const Function& f, unsigned bits, Node& result) const {
        if (leaves[2] == none) return false;
        for (unsigned i = 0; i < 3; ++i) {
            if (!fullMask(f.nodes[leaves[i]].op)) continue;
            for (unsigned j = 0; j < 3; ++j) {
                if (i == j) continue;
                unsigned k = 3 - i - j;
                if (((column[i] & column[j]) | (~column[i] & column[k])) != bits) continue;
                result.inputs = {leaves[i], leaves[j], leaves[k]};
                result.op = Op::SEL;
                return true;
            }
        }
        return false;
    }
};

void combineLogic(Function& f, const Uses& uses, Id id, std::vector<bool>& erase) {
    // If the largest cut has >3 distinct operands, try successively smaller
    // trees. The search and recursion depth are independent of program size.
    for (unsigned limit = Table::maxGates; limit >= 2; --limit) {
        Table t;
        const auto bits = t.visit(f, uses, id, id, limit);
        if (t.count < 2) return;
        if (!t.fits) continue;
        auto& node = f.nodes[id];
        if (!t.select(f, bits, node)) {
            // Ignored inputs can repeat a leaf without introducing any reads
            // of script memory; all operands are already evaluated SSA values.
            for (auto& v : t.leaves)
                if (v == none) v = t.leaves[0];
            node.op = Op::LOP3;
            node.data = bits;
            node.inputs.assign(t.leaves.begin(), t.leaves.end());
        }
        for (unsigned i = 1; i < t.count; ++i)
            erase[t.gates[i]] = true;
        return;
    }
}
} // namespace

void combine(Module& m, std::vector<PassReport>& reports) {
    for (auto& f : m.functions) {
        const CFG cfg(f);
        const Uses uses(f, cfg);
        std::vector<bool> erase(f.nodes.size());
        std::size_t before = cfg.order.size(), removed = 0;
        bool rewritten = false;
        for (Id b : cfg.order) {
            auto& code = f.blocks[b].code;
            before += code.size();
            for (Id id : code)
                rewritten |= exposeWeight(f, uses, id, erase);
            // Consumers first so a larger pattern can absorb nested producers.
            for (auto it = code.rbegin(); it != code.rend(); ++it) {
                Id id = *it;
                if (erase[id]) continue;
                auto op = f.nodes[id].op;
                if (BitMatch{f, uses, id, erase}.match(op)) continue;
                if ((op == Op::ADD || op == Op::SUB) && combineDisplacements(f, uses, id, erase)) {
                    rewritten = true;
                    op = f.nodes[id].op;
                    // Keep a pair of indirect reads at their original use.
                    // Sinking both past a write would require two copies.
                    const auto& base = f.nodes[f.nodes[id].inputs[0]];
                    if ((base.op == Op::ADD || base.op == Op::MUL) &&
                        f.nodes[base.inputs[0]].kind == Kind::load &&
                        f.nodes[base.inputs[1]].kind == Kind::load)
                        continue;
                }
                if ((op == Op::ADD || op == Op::SUB) &&
                    (combineIndexedAddress(f, uses, id, erase) || combineOffset(f, uses, id))) {
                    rewritten = true;
                    continue;
                }
                if (op == Op::ADD || op == Op::FADD)
                    combineSum(f, uses, id, erase);
                else if (op == Op::MUL)
                    rewritten |= combineScale(f, uses, id);
                else if (op == Op::SHL || op == Op::SHR || op == Op::SAR)
                    combineShift(f, uses, id, erase);
                else if (bitwise(op))
                    combineLogic(f, uses, id, erase);
            }
            combinePair(f, uses, f.blocks[b], erase);
            removed += std::erase_if(code, [&](Id id) { return erase[id]; });
        }
        if (removed || rewritten) reports.push_back({f.name, "combine", before, before - removed});
    }
}

} // namespace advcc::ir
