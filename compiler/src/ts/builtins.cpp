#include "emitter.hpp"

#include <bit>
#include <limits>

namespace advcc::ts {
Value Emitter::builtin(const Expression& e) {
    auto operation = e.builtin;
    auto real = [&](double d) { return constant(std::bit_cast<Word>(d), Cell::f64); };
    auto argument = [&](std::size_t n) { return convert(expr(e.args[n]), &number); };
    auto infinity = std::numeric_limits<double>::infinity();
    switch (operation) {
    case Builtin::abs:
    case Builtin::sqrt:
        return {&number, compute(operation == Builtin::abs ? Op::FABS : Op::FSQRT, Cell::f64, {argument(1)})};
    case Builtin::nan:
    case Builtin::finite:
        return {&boolean, compute(Op::FTEST, Cell::mask,
                                  {argument(1), constant(operation == Builtin::nan ? 0x300 : 0x7e)})};
    case Builtin::integer: {
        auto x = argument(1);
        auto finite = compute(Op::FTEST, Cell::mask, {x, constant(0x7e)});
        auto truncated = invoke(Service::round, {x, constant(0)});
        auto whole = compute(Op::FEQ, Cell::mask, {truncated, x});
        return {&boolean, compute(Op::AND, Cell::mask, {finite, whole})};
    }
    case Builtin::min:
    case Builtin::max: {
        bool min = operation == Builtin::min;
        auto value = real(min ? infinity : -infinity);
        auto invalid = constant(0, Cell::mask);
        for (std::size_t n = 1; n < e.args.size(); ++n) {
            auto v = argument(n);
            auto nan = compute(Op::FTEST, Cell::mask, {v, constant(0x300)});
            invalid = compute(Op::OR, Cell::mask, {invalid, nan});
            value = compute(min ? Op::FMIN : Op::FMAX, Cell::f64, {value, v});
        }
        // JS propagates any NaN, VM FMIN/FMAX alone skip a single NaN.
        auto nan = real(std::numeric_limits<double>::quiet_NaN());
        return {&number, compute(Op::SEL, Cell::f64, {invalid, nan, value})};
    }
    case Builtin::floor:
    case Builtin::ceil:
    case Builtin::trunc:
    case Builtin::round:
        return {&number, invoke(Service::round, {argument(1), constant(operation == Builtin::floor   ? 1
                                                                       : operation == Builtin::ceil  ? 2
                                                                       : operation == Builtin::round ? 3
                                                                                                     : 0)})};
    case Builtin::fromCodePoint:
        return {&stringType, invoke(Service::scalar, {argument(1)})};
    default:
        break;
    }
    auto self = expr(e.args[0]->args[0]);
    if (operation == Builtin::charCodeAt)
        return {&number, invoke(Service::code, {self.id, e.args.size() > 1 ? argument(1) : real(0)})};
    if (operation == Builtin::slice || operation == Builtin::substring || operation == Builtin::charAt) {
        auto start = e.args.size() > 1 ? argument(1) : real(0);
        auto end = e.args.size() > 2 ? argument(2) : real(infinity);
        return {&stringType, invoke(Service::slice, {self.id, start, end,
                                                     constant(operation == Builtin::slice       ? 0
                                                              : operation == Builtin::substring ? 1
                                                                                                : 2)})};
    }
    auto pattern = expr(e.args[1]);
    auto start = e.args.size() > 2 ? argument(2) : real(operation == Builtin::endsWith ? infinity : 0);
    auto result = invoke(Service::search, {self.id, pattern.id, start,
                                           constant(operation == Builtin::startsWith ? 1
                                                    : operation == Builtin::endsWith ? 2
                                                                                     : 0)});
    if (operation == Builtin::indexOf) return {&number, result};
    return {&boolean, compute(Op::FLE, Cell::mask, {real(0), result})};
}
} // namespace advcc::ts
