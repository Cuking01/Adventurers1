#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"

#include <algorithm>
#include <map>

namespace advcc::ir {
namespace {

// There are no aggregate extents in the IR. Before splitting *any* object,
// establish that every reachable use of a local address can be rewritten to
// a direct cell access. In particular, different local nodes need not refer
// to different objects, and a dynamic index may reach a neighbouring cell.
struct LocalAccesses {
    const Function& f;
    std::vector<Index> offset;
    std::vector<Id> derived;
    // Key by actual cell, not by the expression used to reach it. Space
    // depends on the number of accesses, even for large, sparse arrays.
    std::map<Index, Type> types;

    explicit LocalAccesses(const Function& fn) : f(fn), offset(fn.nodes.size(), none) {}

    bool derive(Id id, std::size_t base) {
        const Node& n = f.nodes[id];
        if (n.type != Type::pointer) return false;
        Word cell = offset[n.inputs[base]];
        if (n.op != Op::MOV) {
            if (n.op != Op::ADD && !(n.op == Op::SUB && base == 0)) return false;
            const Node& delta = f.nodes[n.inputs[1 - base]];
            if (delta.kind != Kind::constant || (delta.type != Type::i64 && delta.type != Type::u64))
                return false;
            // Accept signed negative indices, but not large unsigned offsets
            // which would wrap back into the frame. Check before narrowing.
            const bool negative = delta.type == Type::i64 && (delta.data >> 63);
            const Word magnitude = negative ? -delta.data : delta.data;
            if (magnitude >= f.locals) return false;
            cell = ((n.op == Op::SUB) != negative) ? cell - magnitude : cell + magnitude;
            if (cell >= f.locals) return false;
        }
        offset[id] = Index(cell);
        derived.push_back(id);
        return true;
    }

    bool instruction(Id id) {
        const Node& n = f.nodes[id];
        if (n.kind == Kind::local) {
            offset[id] = Index(n.data);
        } else if (n.kind == Kind::load || n.kind == Kind::store) {
            const bool store = n.kind == Kind::store;
            if (store && offset[n.inputs[1]] != none) return false; // address escapes as data
            const Id address = n.inputs[0];
            if (offset[address] == none) return f.nodes[address].kind == Kind::global;
            const Type type = store ? f.nodes[n.inputs[1]].type : n.type;
            auto [it, fresh] = types.emplace(offset[address], type);
            if (!fresh && it->second != type) it->second = Type::unit; // mixed representation
        } else {
            for (std::size_t i = 0; i < n.inputs.size(); ++i)
                if (offset[n.inputs[i]] != none) return n.kind == Kind::compute && derive(id, i);
        }
        return true;
    }

    bool analyze() {
        // RPO visits definitions before their uses. Reject address arguments
        // on edges, so a loop-carried pointer never needs a fixed point.
        const CFG cfg(f);
        for (Id b : cfg.order) {
            const Block& block = f.blocks[b];
            for (Id id : block.code)
                if (!instruction(id)) return false;
            const auto& t = block.end;
            if (t.value != none && offset[t.value] != none) return false;
            for (const Edge* e : {&t.yes, &t.no})
                for (Id id : e->arguments)
                    if (offset[id] != none) return false;
        }
        return true;
    }
};
} // namespace

bool scalarize(Function& f) {
    if (!f.locals) return false;
    LocalAccesses pass(f);
    if (!pass.analyze()) return false;

    // Do not change offsets or storage here. All pointer arithmetic must be
    // gone before promote() is free to pack the remaining cells.
    for (Id id : pass.derived)
        f.nodes[id] = {Kind::local, Type::pointer, pass.offset[id]};
    for (Index cell : f.scalars)
        pass.types.erase(cell);
    const auto old = f.scalars.size();
    for (auto [cell, type] : pass.types)
        if (type != Type::unit) f.scalars.push_back(cell);
    if (f.scalars.size() != old) std::ranges::sort(f.scalars);
    return f.scalars.size() != old || !pass.derived.empty();
}

} // namespace advcc::ir
