#include "emitter.hpp"
#include "opcodes.hpp"

#include <bit>
#include <limits>

namespace advcc::ts {

Value Emitter::canonicalKey(Value value) {
    auto type = definite(value.type);
    if (type == &number) {
        // Addition of positive zero converts -0 and preserves all other
        // finite values. A nullable scalar keeps its independent marker.
        value.id = compute(Op::FADD, Cell::f64, {value.id, constant(0, Cell::f64)});
        return value;
    }
    if (type->tag != Tag::sum || std::ranges::find(type->arms, &number) == type->arms.end()) return value;
    if (value.type->missing)
        return choice(
            present(value), value.type, [&] { return canonicalKey(project(value, type, false)); },
            [&] { return value; });
    // Boxed alternatives can be shared by other bindings. Re-box a negative
    // zero only when this key actually holds one.
    auto tag = read(value.id, Cell::u64);
    auto numericTag = compute(Op::EQ, Cell::mask, {tag, constant(layouts.tag(&number))});
    return choice(
        numericTag, type,
        [&] {
            auto item = unpack(value, &number, false);
            auto negativeZero = compute(Op::FTEST, Cell::mask, {item.id, constant(0x08)});
            return choice(
                negativeZero, type, [&] { return Value{&number, constant(0, Cell::f64)}; },
                [&] { return value; });
        },
        [&] { return value; });
}

Value Emitter::instance(Value value, Record* target) {
    if (!target) return predicate(Builtin::isArray, value);
    auto no = [&] { return Value{&boolean, constant(0, Cell::mask)}; };
    auto type = value.type;
    if (type->tag == Tag::optional)
        return choice(
            present(value), &boolean, [&] { return instance(project(value, type->element, false), target); },
            no);
    if (type->tag == Tag::sum)
        return visit(value, &boolean, [&](Value arm) { return instance(arm, target); });
    if (instanceOf(type, target)) return {&boolean, constant(~Word(0), Cell::mask)};
    auto test = [&] {
        auto it = std::ranges::find(layouts.classTests, target);
        auto index = Id(it - layouts.classTests.begin());
        auto table = read(value.id, Cell::pointer);
        auto slot = compute(Op::SUB, Cell::pointer, {table, constant(layouts.classWords() - index / 64)});
        auto bits = compute(Op::AND, Cell::u64, {read(slot, Cell::u64), constant(Word(1) << (index % 64))});
        return Value{&boolean, compute(Op::NE, Cell::mask, {bits, constant(0)})};
    };
    if (type->tag == Tag::shape) {
        auto flag = read(offset(value.extra, Id(1 + type->fields.size() + type->methods.size())), Cell::mask);
        return choice(flag, &boolean, test, no);
    }
    if (type->tag == Tag::record && type->declaration) return test();
    return no();
}

Value Emitter::predicate(Builtin op, Value value) {
    auto no = [&] { return Value{&boolean, constant(0, Cell::mask)}; };
    auto type = value.type;
    if (type->tag == Tag::missing) return no();
    if (type->tag == Tag::optional)
        return choice(
            present(value), &boolean, [&] { return predicate(op, project(value, type->element, false)); },
            no);
    if (type->tag == Tag::sum) return visit(value, &boolean, [&](Value part) { return predicate(op, part); });
    if (op == Builtin::isArray) return {&boolean, constant(arrayLike(type) ? ~Word(0) : 0, Cell::mask)};
    // Number predicates never coerce strings, booleans or objects.
    if (!numeric(type)) return no();
    auto x = convert(value, &number);
    if (op == Builtin::nan || op == Builtin::finite)
        return {&boolean, compute(Op::FTEST, Cell::mask, {x, constant(op == Builtin::nan ? 0x300 : 0x7e)})};
    auto limit = op == Builtin::safeInteger ? 9007199254740991. : std::numeric_limits<double>::max();
    auto valid =
        compute(Op::FLE, Cell::mask,
                {compute(Op::FABS, Cell::f64, {x}), constant(std::bit_cast<Word>(limit), Cell::f64)});
    auto truncated = f.compute(block, Op::FRINT, Cell::f64, {x}, Word(adventure::vm::Rounding::towardZero));
    auto whole = compute(Op::FEQ, Cell::mask, {truncated, x});
    return {&boolean, compute(Op::AND, Cell::mask, {valid, whole})};
}

Value Emitter::sameValue(Value lhs, Value rhs) {
    auto absent = [&] { return Value{&boolean, compute(Op::EQ, Cell::mask, {marker(lhs), marker(rhs)})}; };
    if (lhs.type->tag == Tag::missing || rhs.type->tag == Tag::missing) return absent();
    if (lhs.type->missing || rhs.type->missing) {
        auto both = compute(Op::AND, Cell::mask, {present(lhs), present(rhs)});
        return choice(
            both, &boolean,
            [&] {
                return sameValue(project(lhs, definite(lhs.type), false),
                                 project(rhs, definite(rhs.type), false));
            },
            absent);
    }
    if (lhs.type->tag == Tag::sum) return visit(lhs, &boolean, [&](Value a) { return sameValue(a, rhs); });
    if (rhs.type->tag == Tag::sum) return visit(rhs, &boolean, [&](Value b) { return sameValue(lhs, b); });
    if (numeric(lhs.type) && numeric(rhs.type) && (lhs.type == &number || rhs.type == &number)) {
        auto a = convert(lhs, &number), b = convert(rhs, &number);
        auto test = [&](Id x, Word mask) { return compute(Op::FTEST, Cell::mask, {x, constant(mask)}); };
        auto bothNaN = compute(Op::AND, Cell::mask, {test(a, 0x300), test(b, 0x300)});
        auto eq = compute(Op::FEQ, Cell::mask, {a, b});
        auto sameSign = compute(Op::EQ, Cell::mask, {test(a, 0x08), test(b, 0x08)});
        return {&boolean,
                compute(Op::OR, Cell::mask, {bothNaN, compute(Op::AND, Cell::mask, {eq, sameSign})})};
    }
    return compareUnion("===", lhs, rhs);
}

Value Emitter::builtin(const Expression& e) {
    auto operation = e.builtin;
    auto real = [&](double d) { return constant(std::bit_cast<Word>(d), Cell::f64); };
    auto argument = [&](std::size_t n) { return convert(expr(e.args[n]), &number); };
    auto infinity = std::numeric_limits<double>::infinity();
    // Reduce to a signed residue before F2I, which faults on large
    // or non-finite numbers. Scaling by 2^32 is exact for every
    // integral quotient. Tiny inputs truncate to zero in both steps.
    auto residue = [&](Id x) {
        auto scale = compute(Op::FMUL, Cell::f64, {x, real(0x1p-32)});
        auto q = f.compute(block, Op::FRINT, Cell::f64, {scale}, Word(adventure::vm::Rounding::towardZero));
        auto high = compute(Op::FMUL, Cell::f64, {q, real(0x1p32)});
        auto low = compute(Op::FSUB, Cell::f64, {x, high});
        auto finite = compute(Op::FTEST, Cell::mask, {x, constant(0x7e)});
        auto safe = compute(Op::SEL, Cell::f64, {finite, low, real(0)});
        return compute(Op::F2I, Cell::i64, {safe});
    };
    switch (operation) {
    case Builtin::canonicalKey:
        return canonicalKey(expr(e.args[1]));
    case Builtin::abs:
    case Builtin::sqrt:
        return {&number, compute(operation == Builtin::abs ? Op::FABS : Op::FSQRT, Cell::f64, {argument(1)})};
    case Builtin::sign: {
        auto x = argument(1);
        auto nonzero = compute(Op::FTEST, Cell::mask, {x, constant(0xe7)});
        auto negative = compute(Op::FLT, Cell::mask, {x, real(0)});
        auto sign = compute(Op::SEL, Cell::f64, {negative, real(-1), real(1)});
        return {&number, compute(Op::SEL, Cell::f64, {nonzero, sign, x})};
    }
    case Builtin::clz32:
    case Builtin::imul: {
        auto x = residue(argument(1));
        constexpr auto field = adventure::vm::bitField(0, 32);
        if (operation == Builtin::clz32) {
            auto bits = f.compute(block, Op::BFE, Cell::u64, {x}, field);
            auto count = compute(Op::CLZ, Cell::u64, {bits});
            auto result = compute(Op::SUB, Cell::u64, {count, constant(32)});
            return {&number, compute(Op::U2F, Cell::f64, {result})};
        }
        auto y = residue(argument(2));
        auto product = compute(Op::MUL, Cell::i64, {x, y});
        auto result = f.compute(block, Op::SBFE, Cell::i64, {product}, field);
        return {&number, compute(Op::I2F, Cell::f64, {result})};
    }
    case Builtin::sameValue: {
        auto lhs = expr(e.args[1]);
        return sameValue(lhs, expr(e.args[2]));
    }
    case Builtin::isArray:
    case Builtin::nan:
    case Builtin::finite:
    case Builtin::integer:
    case Builtin::safeInteger:
        return predicate(operation, expr(e.args[1]));
    case Builtin::min:
    case Builtin::max: {
        bool min = operation == Builtin::min;
        auto value = real(min ? infinity : -infinity);
        auto invalid = constant(0, Cell::mask);
        auto include = [&](Id v) {
            auto nan = compute(Op::FTEST, Cell::mask, {v, constant(0x300)});
            invalid = compute(Op::OR, Cell::mask, {invalid, nan});
            value = compute(min ? Op::FMIN : Op::FMAX, Cell::f64, {value, v});
        };
        // Numeric arguments cannot invoke user conversions. Reduce each
        // spread before the next argument can mutate the source, without
        // allocating or materializing a potentially very large argument list.
        auto& list = e.packed ? e.args[1]->args : e.args;
        for (std::size_t n = e.packed ? 0 : 1; n < list.size(); ++n) {
            auto& arg = list[n];
            auto mark = roots;
            auto input = expr(arg);
            if (!arg->spread)
                include(convert(input, &number));
            else if (input.type->tag == Tag::tuple) {
                for (auto& item : input.type->fields)
                    include(convert(load(field(item.type, offset(input.id, item.offset))), &number));
            } else {
                auto count = read(input.id, Cell::u64);
                auto head = f.addBlock(), step = f.addBlock(), done = f.addBlock();
                f.jump(block, head, {constant(0), value, invalid});
                block = head;
                auto i = f.parameter(head, Cell::u64);
                auto result = f.parameter(head, Cell::f64);
                auto anyNaN = f.parameter(head, Cell::mask);
                f.branch(block, compute(Op::ULT, Cell::mask, {i, count}), {step}, {done});
                block = step;
                value = result;
                invalid = anyNaN;
                include(convert(arrayRead(input, i), &number));
                f.jump(block, head, {compute(Op::ADD, Cell::u64, {i, constant(1)}), value, invalid});
                block = done;
                value = result;
                invalid = anyNaN;
            }
            release(mark);
        }
        // JS propagates any NaN, VM FMIN/FMAX alone skip a single NaN.
        auto nan = real(std::numeric_limits<double>::quiet_NaN());
        return {&number, compute(Op::SEL, Cell::f64, {invalid, nan, value})};
    }
    case Builtin::floor:
    case Builtin::ceil:
    case Builtin::trunc:
    case Builtin::round: {
        using adventure::vm::Rounding;
        const auto mode = operation == Builtin::floor   ? Rounding::down
                          : operation == Builtin::ceil  ? Rounding::up
                          : operation == Builtin::round ? Rounding::nearestUp
                                                        : Rounding::towardZero;
        const auto x = argument(1);
        return {&number, f.compute(block, Op::FRINT, Cell::f64, {x}, Word(mode))};
    }
    case Builtin::fromCodePoint:
        return {&stringType, invoke(Service::scalar, {argument(1)})};
    default:
        break;
    }
    auto self = expr(e.args[0]->args[0]);
    auto separator = [&](std::size_t i, char32_t fallback) {
        auto defaultValue = [&] { return slot(true, layouts.string({fallback})); };
        if (i >= e.args.size()) return defaultValue();
        auto input = expr(e.args[i]);
        if (!input.type->missing) return input.id;
        return compute(Op::SEL, Cell::pointer, {present(input), input.id, defaultValue()});
    };
    if (operation == Builtin::arrayJoin)
        return {&stringType, invoke(Service::join, {self.id, separator(1, ',')})};
    if (operation == Builtin::padStart || operation == Builtin::padEnd) {
        auto length = argument(1);
        auto fill = separator(2, ' ');
        return {&stringType,
                invoke(Service::pad, {self.id, length, fill, constant(operation == Builtin::padEnd)})};
    }
    if (operation == Builtin::replace || operation == Builtin::replaceAll) {
        auto pattern = expr(e.args[1]);
        auto replacement = expr(e.args[2]);
        return {&stringType, invoke(Service::replace, {self.id, pattern.id, replacement.id,
                                                       constant(operation == Builtin::replaceAll)})};
    }
    if (operation == Builtin::split) {
        auto pattern = expr(e.args[1]);
        auto limit = constant(0xffffffff);
        if (e.args.size() > 2) {
            auto input = expr(e.args[2]);
            if (input.type->tag != Tag::missing) {
                auto value = project(input, definite(input.type), false);
                auto low = residue(convert(value, &number));
                auto count = f.compute(block, Op::BFE, Cell::u64, {low}, adventure::vm::bitField(0, 32));
                limit =
                    input.type->missing ? compute(Op::SEL, Cell::u64, {present(input), count, limit}) : count;
            }
        }
        return {e.type, invoke(Service::split, {self.id, pattern.id, limit, descriptor(&stringType, true)})};
    }
    if (operation == Builtin::trim || operation == Builtin::trimStart || operation == Builtin::trimEnd) {
        auto mode = operation == Builtin::trim ? 0 : operation == Builtin::trimStart ? 1 : 2;
        return {&stringType, invoke(Service::trim, {self.id, constant(mode)})};
    }
    if (operation == Builtin::repeat) return {&stringType, invoke(Service::repeat, {self.id, argument(1)})};
    auto absent = [&] { return Value{&undefinedType, constant(0, Cell::pointer)}; };
    if (operation == Builtin::codePointAt) {
        auto code = invoke(Service::code, {self.id, argument(1)});
        return choice(
            compute(Op::FEQ, Cell::mask, {code, code}), e.type, [&] { return Value{&number, code}; }, absent);
    }
    if (operation == Builtin::stringAt) {
        auto length = read(self.id, Cell::u64);
        auto i = position(expr(e.args[1]), length, Position::exact);
        return choice(
            compute(Op::ULT, Cell::mask, {i, length}), e.type,
            [&] {
                auto at = compute(Op::U2F, Cell::f64, {i});
                return Value{&stringType, invoke(Service::slice, {self.id, at, at, constant(2)})};
            },
            absent);
    }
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
    auto start =
        e.args.size() > 2
            ? argument(2)
            : real(operation == Builtin::endsWith || operation == Builtin::lastIndexOf ? infinity : 0);
    auto result = invoke(Service::search, {self.id, pattern.id, start,
                                           constant(operation == Builtin::startsWith    ? 1
                                                    : operation == Builtin::endsWith    ? 2
                                                    : operation == Builtin::lastIndexOf ? 3
                                                                                        : 0)});
    if (operation == Builtin::indexOf || operation == Builtin::lastIndexOf) return {&number, result};
    return {&boolean, compute(Op::FLE, Cell::mask, {real(0), result})};
}
} // namespace advcc::ts
