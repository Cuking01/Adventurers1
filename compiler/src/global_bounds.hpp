#pragma once

#include "advcc/ir.hpp"

#include <optional>

namespace advcc::ir::detail {

// ADD(global, index). The count is the suffix of the VM's global segment
// starting at this address. No assumptions about C++ object extents or
// constness are made.
struct GlobalIndex {
    Id index;
    Word count;

    bool bounded(const Function& f) const {
        const auto& offset = f.nodes[index];
        if (offset.kind != Kind::compute || (offset.op != Op::AND && offset.op != Op::UREM)) return false;
        const auto& bound = f.nodes[offset.inputs[1]];
        return bound.kind == Kind::constant &&
               (offset.op == Op::AND ? bound.data < count : bound.data && bound.data <= count);
    }
};

inline std::optional<GlobalIndex> globalIndex(const Function& f, Id pointer, Word globals) {
    const auto& address = f.nodes[pointer];
    if (address.kind != Kind::compute || address.op != Op::ADD) return {};
    Id base = address.inputs[0], index = address.inputs[1];
    if (f.nodes[base].kind != Kind::global) std::swap(base, index);
    if (f.nodes[base].kind != Kind::global || f.nodes[base].data > globals) return {};
    return GlobalIndex{index, globals - f.nodes[base].data + 1};
}

} // namespace advcc::ir::detail
