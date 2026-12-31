#include "scalarize.hpp"
#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "global_bounds.hpp"
#include "predicate.hpp"

#include <algorithm>
#include <bit>
#include <map>

namespace advcc::ir {
namespace {

struct Address {
    Index first = none;
    Index second = none;
    Id condition = none; // nonzero selects second

    explicit operator bool() const { return first != none; }
    bool conditional() const { return condition != none; }
};

// There are no aggregate extents in the IR. Before splitting *any* object,
// establish that every reachable use of a local address can be rewritten to
// direct cell accesses. Different local nodes may name the same cell.
struct LocalAccesses {
    const Function& f;
    detail::AggregatePass& access;
    Word globals;
    std::vector<Address> addresses;
    std::vector<Id> derived;
    std::vector<Id> rewriteBlocks;
    std::size_t reads = 0;
    bool mixed = false;
    // Key by actual cell, not by the expression used to reach it. Space
    // depends on the number of accesses, even for large, sparse arrays.
    std::map<Index, Type> types;

    LocalAccesses(const Function& fn, detail::AggregatePass& pass, Word count)
        : f(fn), access(pass), globals(count), addresses(fn.nodes.size()) {}

    // An optional constant record stride times an index that is zero or
    // a single positive value. Use the existing SSA condition only once.
    bool indexed(Address& address, Id delta) const {
        if (address.conditional()) return false;
        Word stride = 1;
        if (const Node& mul = f.nodes[delta]; mul.kind == Kind::compute && mul.op == Op::MUL) {
            Id factor = mul.inputs[1];
            delta = mul.inputs[0];
            if (f.nodes[factor].kind != Kind::constant) std::swap(factor, delta);
            if (f.nodes[factor].kind != Kind::constant) return false;
            stride = f.nodes[factor].data;
        }
        const Node& choice = f.nodes[delta];
        if (choice.kind != Kind::compute || !stride) return false;
        Word step = 1;
        if (choice.op == Op::AND) {
            Id mask = choice.inputs[1];
            if (f.nodes[mask].kind != Kind::constant) mask = choice.inputs[0];
            if (f.nodes[mask].kind != Kind::constant || !std::has_single_bit(f.nodes[mask].data))
                return false;
            step = f.nodes[mask].data;
        } else if (choice.op == Op::UREM) {
            // Signed remainder may also be -1.
            const Node& denominator = f.nodes[choice.inputs[1]];
            if (denominator.kind != Kind::constant || denominator.data != 2) return false;
        } else if (choice.op == Op::NEG) {
            // A converted comparison is 0 or 1. A raw mask argument is
            // untrusted, so require the actual comparison instruction.
            delta = choice.inputs[0];
            const Node& test = f.nodes[delta];
            if (!fullMask(test.op)) return false;
        } else {
            return false;
        }
        // Bound the product before multiplication, addition or narrowing.
        if (step > (f.locals - 1 - address.first) / stride) return false;
        address.second = address.first + Index(step * stride);
        address.condition = delta;
        return true;
    }

    bool derive(Id id, std::size_t base) {
        const Node& n = f.nodes[id];
        if (n.type != Type::pointer) return false;
        Address address = addresses[n.inputs[base]];
        if (n.op == Op::SEL) {
            // Only two fixed locals, with no local address used as the
            // condition. As for an indexed choice, stores are ineligible.
            if (base != 1 || address.conditional()) return false;
            auto other = addresses[n.inputs[2]];
            if (!other || other.conditional()) return false;
            address = {other.first, address.first, n.inputs[0]};
        } else if (n.op != Op::MOV) {
            if (n.op != Op::ADD && !(n.op == Op::SUB && base == 0)) return false;
            const Id other = n.inputs[1 - base];
            const Node& delta = f.nodes[other];
            // base + bool(test) can already be base - mask(test). Only
            // comparison producers guarantee 0 or -1, never a raw argument.
            if (n.op == Op::SUB && fullMask(delta.op)) {
                if (address.conditional() || address.first + 1 >= f.locals) return false;
                address.second = address.first + 1;
                address.condition = other;
            } else if (delta.type != Type::i64 && delta.type != Type::u64) {
                return false;
            } else if (delta.kind == Kind::constant) {
                // Accept signed negative indices, checking before narrowing.
                const bool negative = delta.type == Type::i64 && (delta.data >> 63);
                const Word magnitude = negative ? -delta.data : delta.data;
                if (magnitude >= f.locals) return false;
                const Word shift = ((n.op == Op::SUB) != negative) ? -magnitude : magnitude;
                if (address.first + shift >= f.locals) return false;
                address.first = Index(address.first + shift);
                if (address.conditional()) {
                    if (address.second + shift >= f.locals) return false;
                    address.second = Index(address.second + shift);
                }
            } else if (n.op != Op::ADD || !indexed(address, other)) {
                return false;
            }
        }
        addresses[id] = address;
        derived.push_back(id);
        return true;
    }

    void note(Index cell, Type type) {
        auto [it, fresh] = types.emplace(cell, type);
        if (!fresh && it->second != type) {
            it->second = Type::unit;
            mixed = true;
        }
    }

    bool instruction(Id id) {
        const Node& n = f.nodes[id];
        if (n.kind == Kind::local) {
            addresses[id] = {Index(n.data)};
        } else if (n.kind == Kind::load || n.kind == Kind::store) {
            const bool store = n.kind == Kind::store;
            if (store && addresses[n.inputs[1]]) return false; // address escapes as data
            const Id pointer = n.inputs[0];
            const Address address = addresses[pointer];
            if (!address) {
                if (f.nodes[pointer].kind == Kind::global) return true;
                const auto range = detail::globalIndex(f, pointer, globals);
                return range && range->bounded(f);
            }
            const Type type = store ? f.nodes[n.inputs[1]].type : n.type;
            note(address.first, type);
            if (address.conditional()) {
                if (store) return false;
                note(address.second, type);
                ++reads;
            }
        } else {
            for (std::size_t i = 0; i < n.inputs.size(); ++i)
                if (addresses[n.inputs[i]]) return n.kind == Kind::compute && derive(id, i);
            if (access.barrier(n)) return false;
        }
        return true;
    }

    bool analyze() {
        // RPO visits definitions before their uses. Reject address arguments
        // on edges, so a loop-carried pointer never needs a fixed point.
        auto order = reachableOrder(f);
        for (Id b : order) {
            const Block& block = f.blocks[b];
            const auto before = reads;
            for (Id id : block.code)
                if (!instruction(id)) return false;
            if (reads != before) rewriteBlocks.push_back(b);
            const auto& t = block.end;
            if (t.value != none && addresses[t.value]) return false;
            for (const Edge* e : {&t.yes, &t.no})
                for (Id id : e->arguments)
                    if (addresses[id]) return false;
        }
        if (mixed) {
            // At most one raw move per access. A conditional pointer
            // could combine two cells of different representations.
            if (reads || f.nodes.size() > none / 2) return false;
            rewriteBlocks = std::move(order);
        }
        return reads <= (none - f.nodes.size()) / 3;
    }

    // Resolve both cells at the original load site. Neither direct access
    // can fail, and promote() turns them into SSA uses of their latest values.
    void rewrite(Function& fn) const {
        // A union's typed member accesses and its implicit word copies
        // share a single SSA history. At the boundaries MOV transports
        // all bits, including a NaN payload or a symbolic pointer.
        auto raw = [&](Id pointer) {
            const Address a = addresses[pointer];
            return mixed && a && types.at(a.first) == Type::unit;
        };
        // Reuse the old address ID for the first alternative. Every use
        // of a conditional address is either rewritten here or in turn
        // was a derived address with its own computed alternatives.
        for (Id id : derived)
            fn.nodes[id] = {Kind::local, Type::pointer, addresses[id].first};
        for (Id b : rewriteBlocks) {
            auto& block = fn.blocks[b];
            std::vector<Id> code;
            auto emit = [&](Node node) {
                code.push_back(Id(fn.nodes.size()));
                fn.nodes.push_back(std::move(node));
                return code.back();
            };
            for (Id id : block.code) {
                if (fn.nodes[id].kind == Kind::load) {
                    const Type type = fn.nodes[id].type;
                    const Id p = fn.nodes[id].inputs[0];
                    const Address a = addresses[p];
                    if (a.conditional()) {
                        Id q = emit({Kind::local, Type::pointer, a.second});
                        Id first = emit({Kind::load, type, 0, {p}});
                        Id second = emit({Kind::load, type, 0, {q}});
                        fn.nodes[id] = {Kind::compute, type, 0, {a.condition, second, first}, Op::SEL};
                    } else if (type != Type::u64 && raw(p)) {
                        const Id bits = emit({Kind::load, Type::u64, 0, {p}});
                        fn.nodes[id] = {Kind::compute, type, 0, {bits}, Op::MOV};
                    }
                } else if (fn.nodes[id].kind == Kind::store) {
                    const Id value = fn.nodes[id].inputs[1];
                    if (fn.nodes[value].type != Type::u64 && raw(fn.nodes[id].inputs[0])) {
                        const Id bits = emit({Kind::compute, Type::u64, 0, {value}, Op::MOV});
                        fn.nodes[id].inputs[1] = bits;
                    }
                }
                code.push_back(id);
            }
            block.code = std::move(code);
        }
    }
};

// The first scan of a recursive function sees its fixed fields before
// local addresses have been canonicalized. Prove the offset in full
// word width, rejecting one-past and wrapping addresses.
bool directCell(const Function& f, Id address) {
    const auto& n = f.nodes[address];
    if (n.kind == Kind::global || n.kind == Kind::local) return true;
    if (n.kind != Kind::compute || n.op != Op::ADD) return false;
    Id base = n.inputs[0], delta = n.inputs[1];
    if (f.nodes[base].kind != Kind::local) std::swap(base, delta);
    return f.nodes[base].kind == Kind::local && f.nodes[delta].kind == Kind::constant &&
           f.nodes[delta].data < f.locals - f.nodes[base].data;
}
} // namespace

// Build the summary lazily. A direct access to an argument or an
// arbitrary pointer may observe caller storage even if the address is not
// passed directly. A direct global or callee-local access cannot do so.
void detail::AggregatePass::analyzeCalls() {
    const Module& m = *module;
    mayAccessCaller.resize(m.functions.size());
    std::vector<std::vector<Id>> callers(m.functions.size());
    std::vector<Id> queue;
    auto mark = [&](Id i) {
        if (!mayAccessCaller[i]) {
            mayAccessCaller[i] = true;
            queue.push_back(i);
        }
    };
    for (Id i = 0; i < m.functions.size(); ++i) {
        const Function& f = m.functions[i];
        for (Id b : reachableOrder(f)) {
            if (mayAccessCaller[i]) break;
            for (Id id : f.blocks[b].code) {
                const auto& n = f.nodes[id];
                if (n.kind == Kind::call) {
                    callers[n.data].push_back(i);
                } else if (n.kind == Kind::load || n.kind == Kind::store) {
                    if (!directCell(f, n.inputs[0])) mark(i);
                } else if (barrier(n)) {
                    mark(i);
                }
            }
        }
    }
    // A whole recursive component remains private if none of its members
    // or callees can observe their caller's frame.
    for (std::size_t p = 0; p < queue.size(); ++p)
        for (Id caller : callers[queue[p]])
            mark(caller);
}

bool detail::AggregatePass::barrier(const Node& n) {
    if (n.kind == Kind::call) {
        if (!module) return true;
        if (mayAccessCaller.empty()) analyzeCalls();
        return mayAccessCaller[n.data];
    }
    if (n.kind == Kind::system) return true;
    return n.kind == Kind::callIndirect;
}

bool scalarize(Function& f) {
    return detail::AggregatePass{}(f);
}

bool detail::AggregatePass::operator()(Function& f) {
    if (!f.locals) return false;
    LocalAccesses pass(f, *this, module ? module->globals.size() : 0);
    if (!pass.analyze()) return false;

    // Do not change offsets or storage here. All pointer arithmetic must be
    // gone before promote() is free to pack the remaining cells.
    pass.rewrite(f);
    for (Index cell : f.scalars)
        pass.types.erase(cell);
    const auto old = f.scalars.size();
    for (const auto& cell : pass.types)
        f.scalars.push_back(cell.first);
    if (f.scalars.size() != old) std::ranges::sort(f.scalars);
    return f.scalars.size() != old || !pass.derived.empty() || pass.mixed;
}

} // namespace advcc::ir
