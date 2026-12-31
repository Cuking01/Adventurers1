#pragma once

#include "advcc/analysis.hpp"
#include "ast.hpp"
#include "opcodes.hpp"

namespace advcc::cpp {

// writeScalar emits a private load / BFI / store triple for each fixed slice.
// Join those triples before publishing the object, leaving every RHS in place.
// Nothing here depends on the linker's optimization level.
class PackedStores {
    ir::Function& f;
    struct Write {
        Id load, insert, store;
    };
    std::vector<Write> pending;
    Index cell = none;

    Index localCell(Id address) const {
        const auto& node = f.nodes[address];
        if (node.kind == ir::Kind::local) return node.data < f.locals ? Index(node.data) : none;
        // offset() can materialize a fresh address for each member.
        if (node.op != Op::ADD || node.type != ir::Type::pointer) return none;
        const auto& base = f.nodes[node.inputs[0]];
        const auto& delta = f.nodes[node.inputs[1]];
        if (base.kind != ir::Kind::local || base.data >= f.locals || delta.kind != ir::Kind::constant ||
            delta.data >= f.locals - base.data)
            return none;
        return Index(base.data + delta.data);
    }

    Index destination(Write write) const {
        const auto& insert = f.nodes[write.insert];
        if (insert.op != Op::BFI || insert.inputs[0] != write.load) return none;
        auto address = f.nodes[write.load].inputs[0];
        const auto& result = f.nodes[write.store];
        if (result.kind != ir::Kind::store || result.inputs[0] != address || result.inputs[1] != write.insert)
            return none;
        return localCell(address);
    }

    bool transparent(const ir::Node& n) const {
        using enum ir::Kind;
        switch (n.kind) {
        case constant:
        case global:
        case function:
        case local:
            return true;
        case compute:
            return !ir::mayFault(n.op);
        case load: {
            Index other = localCell(n.inputs[0]);
            return other != none && other != cell;
        }
        default:
            return false;
        }
    }

    void flush(Id block) {
        auto& code = f.blocks[block].code;
        auto [load, insert, store] = pending.back();
        if (pending.size() == 1) {
            code.insert(code.end(), {load, insert, store});
            pending.clear();
            return;
        }

        // Later writes win, bit by bit. A fully superseded write loses only
        // its insertion, never the expression that computed the stored value.
        Word covered = 0, fixed = 0, bits = 0, dynamic = 0;
        for (auto it = pending.rbegin(); it != pending.rend(); ++it) {
            const auto& node = f.nodes[it->insert];
            const auto control = Index(node.data);
            BitField field{adventure::vm::fieldWidth(control), adventure::vm::fieldPosition(control)};
            Word live = field.mask() & ~covered;
            covered |= field.mask();
            if (!live) {
                it->insert = none;
                continue;
            }
            Id value = node.inputs[1];
            while (f.nodes[value].op == Op::MOV)
                value = f.nodes[value].inputs[0];
            if (f.nodes[value].kind == ir::Kind::constant) {
                fixed |= live;
                bits |= field.insert(0, f.nodes[value].data) & live;
                it->insert = none;
            } else {
                dynamic |= field.mask();
            }
        }

        // Seed a fully initialized word from its constant fields. For partial
        // coverage retain the original word. If an earlier dynamic slice
        // overlaps later constants, apply those constants last.
        auto literal = [&](Word value) { return f.constant(block, value, ir::Type::u64); };
        Id result = load;
        if (covered != ~Word{}) {
            code.push_back(load);
        } else if (dynamic & fixed) {
            result = literal(0);
        } else {
            result = literal(bits);
            fixed = bits = 0;
        }
        for (auto write : pending) {
            if (write.insert == none) continue;
            f.nodes[write.insert].inputs[0] = result;
            result = write.insert;
            code.push_back(result);
        }
        if (fixed != bits) result = f.compute(block, Op::AND, ir::Type::u64, {result, literal(~fixed)});
        if (bits) result = f.compute(block, Op::OR, ir::Type::u64, {result, literal(bits)});
        f.nodes[store].inputs[1] = result;
        code.push_back(store);
        pending.clear();
    }

  public:
    explicit PackedStores(ir::Function& f) : f(f) {}
    void run() {
        for (Id b = 0; b < f.blocks.size(); ++b) {
            auto& code = f.blocks[b].code;
            if (code.size() < 6) continue;
            // Reopen this block to emit the packed value before its terminator.
            auto end = std::exchange(f.blocks[b].end, ir::Terminator{});
            auto original = std::move(code);
            code.clear();
            code.reserve(original.size());
            for (std::size_t i = 0; i < original.size(); ++i) {
                auto id = original[i];
                if (f.nodes[id].kind == ir::Kind::load && i + 2 < original.size()) {
                    Write write{id, original[i + 1], original[i + 2]};
                    if (auto dest = destination(write); dest != none) {
                        if (!pending.empty() && dest != cell) flush(b);
                        cell = dest;
                        pending.push_back(write);
                        i += 2;
                        continue;
                    }
                }
                if (!pending.empty() && !transparent(f.nodes[id])) flush(b);
                code.push_back(id);
            }
            if (!pending.empty()) flush(b);
            f.blocks[b].end = std::move(end);
        }
    }
};
} // namespace advcc::cpp
