#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"

#include <algorithm>
#include <array>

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

bool bitwise(Op op) {
    return op == Op::AND || op == Op::OR || op == Op::XOR || op == Op::NOT;
}

// Recognize mask-producing instructions, not arbitrary words used as branch
// conditions. A value of 1 selects just the low bit in a bitwise mux.
bool fullMask(Op op) {
    switch (op) {
    case Op::EQ:
    case Op::NE:
    case Op::ULT:
    case Op::ULE:
    case Op::SLT:
    case Op::SLE:
    case Op::FEQ:
    case Op::FLT:
    case Op::FLE:
    case Op::FTEST:
        return true;
    default:
        return false;
    }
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
        for (Id b : cfg.order) {
            auto& code = f.blocks[b].code;
            before += code.size();
            // Consumers first so a larger pattern can absorb nested producers.
            for (auto it = code.rbegin(); it != code.rend(); ++it) {
                Id id = *it;
                if (erase[id]) continue;
                const auto op = f.nodes[id].op;
                if (op == Op::ADD || op == Op::FADD)
                    combineSum(f, uses, id, erase);
                else if (bitwise(op))
                    combineLogic(f, uses, id, erase);
            }
            removed += std::erase_if(code, [&](Id id) { return erase[id]; });
        }
        if (removed) reports.push_back({f.name, "combine", before, before - removed});
    }
}

} // namespace advcc::ir
