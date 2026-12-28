#pragma once
#include "advcc/ir.hpp"
#include <stdexcept>

// Generate a small SYS probe for optimizer tests. Copy observed values to
// consecutive cells, then use the status as the scalar test result.
namespace probes {
inline advcc::ir::Id emit(advcc::ir::Function& f, advcc::ir::Id block, advcc::ir::Type type,
                          unsigned number = 0, std::initializer_list<advcc::ir::Id> values = {}) {
    using namespace advcc::ir;
    Id buffer = none;
    for (auto value : values) {
        auto p = f.emit(block, {Kind::local, Type::pointer, f.locals++});
        if (buffer == none) buffer = p;
        f.emit(block, {Kind::store, Type::unit, 0, {p, value}});
    }
    if (buffer == none) buffer = f.constant(block, 0, Type::pointer);
    auto call = f.emit(
        block, {Kind::system,
                Type::u64,
                0,
                {f.constant(block, number, Type::u64), buffer, f.constant(block, values.size(), Type::u64)}});
    return type == Type::i64 ? f.compute(block, Op::MOV, type, {call}) : call;
}
inline adventure::vm::SystemCall handler(unsigned size, unsigned cost, auto fn) {
    return {[=](auto) { return cost; },
            [=](auto buffer) {
                if (buffer.size() != size) throw std::logic_error("invalid probe buffer");
                adventure::vm::Word result = 0;
                if (!fn(buffer, std::span(&result, 1))) throw adventure::vm::RejectCall{};
                return result;
            }};
}
} // namespace probes
