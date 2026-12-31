#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"

#include <algorithm>
#include <iostream>
#include <random>
#include <stdexcept>

using namespace advcc::ir;
namespace vm = adventure::vm;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
Word run(const vm::Program& program, std::vector<Word> args, vm::Fault expected = vm::Fault::none) {
    vm::Machine machine(program);
    auto frame = machine.entryFrame();
    CHECK(frame.size() > args.size());
    std::copy(args.begin(), args.end(), frame.begin() + 1);
    CHECK(machine.execute().fault == expected);
    return frame[0];
}

template <class Check> void compare(Module& m, std::size_t count, Check check) {
    verify(m);
    auto& f = m.functions[0];
    auto parameters = f.blocks[0].parameters, scalars = f.scalars;
    auto locals = f.locals;
    auto original = lower(m, false);
    check(original);
    CHECK(simplifyCFG(f));
    verify(m);
    CHECK(CFG(f).order.size() == count);
    CHECK(f.blocks[0].parameters == parameters && f.locals == locals && f.scalars == scalars);
    CHECK(!simplifyCFG(f));
    check(lower(m, false));
    check(lower(m));
}

void identicalArms() {
    Module m;
    auto& f = m.functions.emplace_back("condition still faults", Type::i64);
    f.locals = 4;
    f.scalars = {0, 3};
    Id left = f.addBlock(), right = f.addBlock(), join = f.addBlock(), done = f.addBlock();
    f.addBlock(); // preexisting unterminated, unreachable block
    Id x = f.parameter(0, Type::i64), six = f.constant(0, 6);
    Id condition = f.compute(0, Op::SDIV, Type::i64, {six, x});
    f.branch(0, condition, {left, {x}}, {right});
    f.jump(left, join, {f.parameter(left, Type::i64)});
    f.jump(right, join, {x});
    Id p = f.parameter(join, Type::i64);
    Id sum = f.compute(join, Op::ADD, Type::i64, {p, six});
    f.jump(join, done, {sum, p});
    Id a = f.parameter(done, Type::i64), b = f.parameter(done, Type::i64);
    f.ret(done, f.compute(done, Op::MUL, Type::i64, {a, b}));

    auto before = lower(m, false).code.size();
    compare(m, 1, [](const auto& program) {
        CHECK(run(program, {3}) == 27 && run(program, {8}) == 112);
        run(program, {0}, vm::Fault::divideByZero);
    });
    CHECK(lower(m, false).code.size() < before);
}

void repeatedResultTest() {
    for (bool directOnTrue : {true, false}) {
        Module m;
        auto& f = m.functions.emplace_back("checked result", Type::i64);
        Id via = f.addBlock(), join = f.addBlock(), direct = f.addBlock(), other = f.addBlock();
        Id condition = f.parameter(0, Type::i64), divisor = f.parameter(0, Type::i64);
        Id four = f.constant(0, 4), seven = f.constant(0, 7);
        auto branch = [&](Id b, Edge fast, Edge slow) {
            if (!directOnTrue) std::swap(fast, slow);
            f.branch(b, condition, fast, slow);
        };
        branch(0, {join, {four, seven}}, {via});
        Id quotient = f.compute(via, Op::SDIV, Type::i64, {seven, divisor});
        f.jump(via, join, {quotient, four});
        Id first = f.parameter(join, Type::i64), second = f.parameter(join, Type::i64);
        // The return block uses one parameter directly and the other via
        // an edge, so bypassing just the repeated condition is insufficient.
        branch(join, {direct, {second}}, {other});
        Id copy = f.parameter(direct, Type::i64);
        f.ret(direct, f.compute(direct, Op::SUB, Type::i64, {copy, first}));
        f.ret(other, f.compute(other, Op::ADD, Type::i64, {first, second}));
        compare(m, 3, [&](const auto& program) {
            CHECK(run(program, {directOnTrue, 0}) == 3);
            CHECK(run(program, {!directOnTrue, 1}) == 11);
            run(program, {!directOnTrue, 0}, vm::Fault::divideByZero);
        });
    }
}

void distinctArms() {
    Module m;
    auto& f = m.functions.emplace_back("different copies", Type::i64);
    Id via = f.addBlock(), join = f.addBlock();
    Id cond = f.parameter(0, Type::i64), x = f.constant(0, 4), y = f.constant(0, 7);
    f.branch(0, cond, {via, {x, y}}, {via, {y, x}});
    Id p = f.parameter(via, Type::i64), q = f.parameter(via, Type::i64);
    f.jump(via, join, {q, p, p, y});
    Id a = f.parameter(join, Type::i64), b = f.parameter(join, Type::i64);
    Id c = f.parameter(join, Type::i64), d = f.parameter(join, Type::i64);
    Id ab = f.compute(join, Op::SUB, Type::i64, {a, b});
    Id cd = f.compute(join, Op::ADD, Type::i64, {c, d});
    f.ret(join, f.compute(join, Op::ADD, Type::i64, {ab, cd}));
    compare(m, 2, [](const auto& program) { CHECK(run(program, {1}) == 14 && run(program, {0}) == 11); });
    const auto& branch = f.blocks.front().end;
    CHECK(branch.kind == End::branch && branch.yes.block == join && branch.no.block == join);
    CHECK((branch.yes.arguments == std::vector<Id>{y, x, x, y}));
    CHECK((branch.no.arguments == std::vector<Id>{x, y, y, y}));
}

void escapingParameter() {
    Module m;
    auto& f = m.functions.emplace_back("dominating parameter", Type::i64);
    Id join = f.addBlock(), done = f.addBlock();
    Id x = f.parameter(0, Type::i64), two = f.constant(0, 2);
    f.branch(0, x, {join, {x}}, {join, {two}});
    Id p = f.parameter(join, Type::i64);
    f.jump(join, done);
    f.ret(done, f.compute(done, Op::ADD, Type::i64, {p, two}));
    compare(m, 2, [](const auto& program) { CHECK(run(program, {0}) == 4 && run(program, {5}) == 7); });
    CHECK(f.blocks[join].parameters == std::vector<Id>{p});
}

void loopAndBreak() {
    Module m;
    auto& f = m.functions.emplace_back("swap on continue", Type::i64);
    Id header = f.addBlock(), body = f.addBlock(), via = f.addBlock(), again = f.addBlock(),
       exit = f.addBlock();
    Id n = f.parameter(0, Type::i64), one = f.constant(0, 1), three = f.constant(0, 3);
    f.jump(0, header, {one, three, n});
    Id x = f.parameter(header, Type::i64), y = f.parameter(header, Type::i64),
       i = f.parameter(header, Type::i64);
    f.branch(header, i, {body}, {exit, {x}});
    Id next = f.compute(body, Op::SUB, Type::i64, {i, one});
    Id stop = f.compute(body, Op::EQ, Type::mask, {i, three});
    f.branch(body, stop, {exit, {y}}, {via, {x, y, next}});
    Id a = f.parameter(via, Type::i64), b = f.parameter(via, Type::i64), c = f.parameter(via, Type::i64);
    f.jump(via, again, {c, b, a});
    Id k = f.parameter(again, Type::i64), u = f.parameter(again, Type::i64),
       v = f.parameter(again, Type::i64);
    f.jump(again, header, {u, v, k});
    f.ret(exit, f.parameter(exit, Type::i64));
    compare(m, 4, [](const auto& program) {
        for (Word n = 0; n < 20; ++n)
            CHECK(run(program, {n}) == (n % 2 ? 3u : 1u));
    });
    CHECK((f.blocks[body].end.no.arguments == std::vector<Id>{y, x, next}));
}

void jumpCycle() {
    Module m;
    auto& f = m.functions.emplace_back("nonterminating", Type::i64);
    Id first = f.addBlock(), second = f.addBlock();
    Id x = f.parameter(0, Type::i64), y = f.constant(0, 5);
    f.branch(0, x, {first, {x, y}}, {second, {x, y}});
    Id p = f.parameter(first, Type::i64), q = f.parameter(first, Type::i64);
    f.jump(first, second, {q, p});
    Id r = f.parameter(second, Type::i64), s = f.parameter(second, Type::i64);
    f.jump(second, first, {r, s});
    compare(m, 2, [](const auto& program) { run(program, {9}, vm::Fault::budget); });
    const auto& loop = f.blocks[f.blocks[0].end.yes.block];
    CHECK(loop.end.kind == End::jump && loop.end.yes.block == f.blocks[0].end.yes.block);
    CHECK(loop.end.yes.arguments[0] == loop.parameters[1] && loop.end.yes.arguments[1] == loop.parameters[0]);
}

void conditionalEffects() {
    Module m;
    m.globals = {17};
    auto& f = m.functions.emplace_back("conditional store", Type::i64);
    Id via = f.addBlock(), effect = f.addBlock(), skip = f.addBlock(), exit = f.addBlock();
    Id take = f.parameter(0, Type::i64), divisor = f.parameter(0, Type::i64);
    Id addr = f.emit(0, {Kind::global, Type::pointer, 1});
    f.branch(0, take, {via}, {skip});
    f.jump(via, effect);
    Id value = f.constant(effect, 99);
    f.emit(effect, {Kind::store, Type::unit, 0, {addr, value}});
    f.compute(effect, Op::UDIV, Type::i64, {value, divisor});
    f.jump(effect, exit);
    f.jump(skip, exit);
    f.ret(exit, f.emit(exit, {Kind::load, Type::i64, 0, {addr}}));
    compare(m, 3, [](const auto& program) {
        CHECK(run(program, {0, 0}) == 17 && run(program, {1, 1}) == 99);
        vm::Machine machine(program);
        machine.entryFrame()[1] = 1;
        CHECK(machine.execute().fault == vm::Fault::divideByZero);
        CHECK(machine.memory()[adventure::vm::globalBase] == 99);
    });
}

void shortCircuit() {
    for (bool any : {false, true}) {
        Module m;
        m.globals = {17};
        auto& f = m.functions.emplace_back(any ? "or" : "and", Type::i64);
        Id rhs = f.addBlock(), test = f.addBlock(), yes = f.addBlock(), no = f.addBlock();
        Id left = f.parameter(0, Type::i64), divisor = f.parameter(0, Type::i64);
        Id address = f.emit(0, {Kind::global, Type::pointer, 1});
        Id two = f.constant(0, 2), five = f.constant(0, 5);
        Edge done{test, {five, left, two}}, more{rhs};
        f.branch(0, left, any ? done : more, any ? more : done);
        f.emit(rhs, {Kind::store, Type::unit, 0, {address, five}});
        Id right = f.compute(rhs, Op::UDIV, Type::i64, {two, divisor});
        f.jump(rhs, test, {two, right, five});
        Id x = f.parameter(test, Type::i64), cond = f.parameter(test, Type::i64),
           y = f.parameter(test, Type::i64);
        f.branch(test, cond, {yes, {y, x}}, {no, {x, y}});
        for (Id b : {yes, no}) {
            Id a = f.parameter(b, Type::i64), c = f.parameter(b, Type::i64);
            f.ret(b, f.compute(b, Op::SUB, Type::i64, {a, c}));
        }

        compare(m, 4, [&](const auto& program) {
            for (Word value : {Word{0}, Word{1}, Word{1} << 63, ~Word{0}}) {
                bool skipped = (value != 0) == any;
                for (Word d : {0, 1, 7}) {
                    vm::Machine machine(program);
                    auto frame = machine.entryFrame();
                    frame[1] = value;
                    frame[2] = d;
                    auto result = machine.execute();
                    CHECK(machine.memory()[adventure::vm::globalBase] == (skipped ? 17u : 5u));
                    if (!skipped && !d)
                        CHECK(result.fault == vm::Fault::divideByZero);
                    else {
                        const bool positive = skipped ? !any : d == 1;
                        CHECK(result && frame[0] == (positive ? Word(3) : -Word(3)));
                    }
                }
            }
        });
        CHECK(f.blocks[0].end.yes.block == (any ? yes : rhs));
        CHECK(f.blocks[0].end.no.block == (any ? rhs : no));
        CHECK(f.blocks[rhs].end.value == right);
    }
}

void branchArguments() {
    Module m;
    auto& f = m.functions.emplace_back("two arms to one test", Type::i64);
    Id test = f.addBlock(), caught = f.addBlock(), done = f.addBlock();
    Id input = f.parameter(0, Type::i64), fixed = f.constant(0, 42);
    f.branch(0, input, {test, {input}}, {test, {fixed}});
    Id p = f.parameter(test, Type::i64);
    f.branch(test, p, {done, {p}}, {caught});
    f.blocks[caught].end = {End::trap, fixed};
    f.ret(done, f.parameter(done, Type::i64));
    compare(m, 2, [&](const auto& program) {
        CHECK(run(program, {0}) == 42);
        CHECK(run(program, {49}) == 49);
    });
    CHECK(f.blocks[0].end.yes.arguments == std::vector<Id>{input});
    CHECK(f.blocks[0].end.no.arguments == std::vector<Id>{fixed});
    CHECK(f.blocks[test].end.kind == End::missing && f.blocks[caught].end.kind == End::missing);
}

void partialShortcut() {
    Module m;
    auto& f = m.functions.emplace_back("only one known arm", Type::i64);
    Id test = f.addBlock(), yes = f.addBlock(), no = f.addBlock();
    Id x = f.parameter(0, Type::i64), y = f.parameter(0, Type::i64);
    f.branch(0, x, {test, {x}}, {test, {y}});
    f.branch(test, f.parameter(test, Type::i64), {yes}, {no});
    f.ret(yes, f.constant(yes, 1));
    f.ret(no, f.constant(no, 0));
    compare(m, 4, [&](const auto& program) {
        for (Word a : {0, 1})
            for (Word b : {0, 1})
                CHECK(run(program, {a, b}) == (a || b));
    });
    CHECK(f.blocks[0].end.yes.block == yes && f.blocks[0].end.no.block == test);
}

void edgeComparisons() {
    using enum Op;
    // The first edge is unknown on purpose. The second has a single
    // known outcome (or -1 when it cannot safely skip the comparison).
    struct Case {
        Op op;
        unsigned left, right;
        int taken;
    };
    constexpr Case cases[]{{EQ, 0, 0, 1},  {NE, 0, 0, 0},   {ULE, 0, 0, 1},  {SLT, 0, 0, 0}, {ULT, 0, 2, 0},
                           {ULT, 3, 0, 0}, {ULE, 2, 0, 1},  {ULE, 0, 3, 1},  {SLT, 0, 4, 0}, {SLT, 5, 0, 0},
                           {SLE, 4, 0, 1}, {SLE, 0, 5, 1},  {SLT, 4, 2, 1},  {ULT, 4, 2, 0}, {NE, 5, 3, 1},
                           {EQ, 2, 5, 0},  {SLT, 0, 2, -1}, {ULE, 0, 2, -1}, {FEQ, 0, 0, -1}};
    constexpr Word sign = Word{1} << 63;
    constexpr Word inputs[]{0, 1, sign, sign - 1, ~Word{}, 0x7ff800000000002aULL};
    for (auto [op, left, right, taken] : cases) {
        Module m;
        auto& f = m.functions.emplace_back("score on a known edge", Type::i64);
        const auto test = f.addBlock(), yes = f.addBlock(), no = f.addBlock();
        Id flag = f.parameter(0, Type::i64);
        Id values[]{f.parameter(0, Type::i64), f.parameter(0, Type::i64), f.constant(0, 0),
                    f.constant(0, ~Word{}),    f.constant(0, sign),       f.constant(0, sign - 1)};
        f.branch(0, flag, {test, {values[0], values[1]}}, {test, {values[left], values[right]}});
        Id a = f.parameter(test, Type::i64), b = f.parameter(test, Type::i64);
        Id cmp = f.compute(test, op, Type::mask, {a, b});
        f.branch(test, cmp, {yes, {b, a}}, {no, {a, b}});
        for (Id arm : {yes, no}) {
            Id p = f.parameter(arm, Type::i64), q = f.parameter(arm, Type::i64);
            f.ret(arm, f.compute(arm, arm == yes ? ADD : SUB, Type::i64, {p, q}));
        }
        auto before = lower(m, false);
        CHECK(simplifyCFG(f) == (taken >= 0));
        verify(m);
        CHECK(f.blocks[0].end.yes.block == test);
        CHECK(f.blocks[0].end.no.block == (taken < 0 ? test : taken ? yes : no));
        auto after = lower(m);
        for (Word take : {0, 1})
            for (Word x : inputs)
                for (Word y : inputs)
                    CHECK(run(before, {take, x, y}) == run(after, {take, x, y}));
    }
}

void relatedComparisons() {
    using enum Op;
    // The second test gets its operands through block parameters. Inverse
    // inequalities exchange operands. Mixing signedness or ignoring unordered
    // floating-point pairs is never justified by such an edge.
    struct Case {
        Op first, second;
        bool swap;
        int relation; // 1 same, -1 inverse, 0 unknown
    };
    constexpr Case cases[]{{EQ, NE, false, -1}, {NE, EQ, true, -1}, {NE, NE, true, 1},
                           {ULT, ULE, true, -1}, {SLE, SLT, true, -1}, {SLT, SLT, false, 1},
                           {ULT, ULE, false, 0}, {SLT, ULE, true, 0}, {SLT, SLT, true, 0},
                           {FLT, FLE, true, 0}, {FEQ, NE, true, 0}};
    constexpr Word values[]{0, 1, ~Word{}, Word{1} << 63, 0x7ff8000000000001ULL};
    for (auto [first, second, swap, relation] : cases) {
        for (bool positive : {false, true}) {
            Module m;
            auto& f = m.functions.emplace_back("dependent guards", Type::i64);
            auto x = f.parameter(0, Type::i64), y = f.parameter(0, Type::i64);
            auto guard = f.addBlock(), yes = f.addBlock(), no = f.addBlock(), skip = f.addBlock();
            Edge via{guard, {x, y}}, other{skip};
            auto a = f.compute(0, first, Type::mask, {x, y});
            f.branch(0, a, positive ? via : other, positive ? other : via);
            auto p = f.parameter(guard, Type::i64), q = f.parameter(guard, Type::i64);
            if (swap) std::swap(p, q);
            auto b = f.compute(guard, second, Type::mask, {p, q});
            f.branch(guard, b, {yes, {q}}, {no, {p}});
            f.ret(yes, f.parameter(yes, Type::i64));
            f.ret(no, f.parameter(no, Type::i64));
            f.ret(skip, f.constant(skip, 5));
            auto before = lower(m, false);
            CHECK(simplifyCFG(f) == (relation != 0));
            verify(m);
            CHECK(CFG(f).order.size() == (relation ? 3 : 5));
            auto after = lower(m);
            for (auto left : values)
                for (auto right : values)
                    CHECK(run(before, {left, right}) == run(after, {left, right}));
        }
    }
}

void retainedTests() {
    for (int reason = 0; reason < 5; ++reason) {
        Module m;
        auto& f = m.functions.emplace_back("cannot skip test", Type::i64);
        Id test = f.addBlock(), yes = f.addBlock(), no = f.addBlock();
        Id input = f.parameter(0, Type::i64), other = f.parameter(0, Type::i64);
        f.branch(0, input, {test, {input}}, {test, {other}});
        Id p = f.parameter(test, Type::i64);
        Edge positive{yes};
        Id result = input, condition = p;
        if (reason == 0) {
            result = p; // used outside its defining block
        } else if (reason == 1) {
            f.compute(test, Op::UDIV, Type::i64, {p, other}); // may trap
        } else if (reason == 2) {
            // A narrow edge may not duplicate an arbitrarily wide copy.
            for (int i = 0; i < 10; ++i) {
                result = f.parameter(yes, Type::i64);
                positive.arguments.push_back(p);
            }
        } else {
            // Even when the result is provable, the value must still
            // reach the successor, via an edge or a dominated direct use.
            condition = f.compute(test, Op::EQ, Type::mask, {p, p});
            Id value = condition;
            if (reason == 3) {
                positive.arguments.push_back(value);
                value = f.parameter(yes, Type::mask);
            }
            result = f.compute(yes, Op::MOV, Type::i64, {value});
        }
        f.branch(test, condition, std::move(positive), {no});
        f.ret(yes, result);
        f.ret(no, other);
        verify(m);
        CHECK(!simplifyCFG(f));
        verify(m);
        if (reason == 1) run(lower(m), {1, 0}, vm::Fault::divideByZero);
    }
}

void mergedParameterInSuccessor() {
    Module m;
    auto& f = m.functions.emplace_back("external use of merged parameter", Type::i64);
    Id init = f.addBlock(), trap = f.addBlock(), done = f.addBlock();
    Id input = f.parameter(0, Type::i64);
    f.jump(0, init, {input});
    Id p = f.parameter(init, Type::i64);
    f.branch(init, p, {trap}, {done});
    f.blocks[trap].end = {End::trap, p};
    f.ret(done, p);
    compare(m, 3, [](const auto& program) {
        CHECK(run(program, {0}) == 0);
        vm::Machine machine(program);
        machine.entryFrame()[1] = 42;
        auto result = machine.execute();
        CHECK(result.fault == vm::Fault::trap && result.trapCode == 42);
    });
}

void valueChoices() {
    for (Op op : {Op::SLT, Op::SLE, Op::ULT, Op::ULE, Op::FLT, Op::FLE}) {
        const bool sign = op == Op::SLT || op == Op::SLE;
        const bool fp = op == Op::FLT || op == Op::FLE;
        auto type = fp ? Type::f64 : sign ? Type::i64 : Type::u64;
        for (bool reverse : {false, true}) {
            Module m;
            auto& f = m.functions.emplace_back("choice", type);
            Id a = f.parameter(0, type), b = f.parameter(0, type);
            Id cmp = f.compute(0, op, Type::mask, {a, b});
            Id yes = f.addBlock();
            if (reverse) {
                auto no = f.addBlock();
                f.branch(0, cmp, {yes}, {no});
                f.ret(yes, b);
                f.ret(no, a);
            } else {
                f.branch(0, cmp, {yes, {a}}, {yes, {b}});
                f.ret(yes, f.parameter(yes, type));
            }
            auto original = lower(m, false);
            optimize(m, 2);
            auto code = lower(m);
            CHECK(code.code.size() == (fp ? 3u : 2u));
            CHECK(code.code[0].op == (fp     ? op
                                      : sign ? (reverse ? Op::SMAX : Op::SMIN)
                                             : (reverse ? Op::UMAX : Op::UMIN)));
            if (fp) CHECK(code.code[1].op == Op::SEL);
            constexpr Word values[]{0,
                                    1,
                                    ~Word(0),
                                    Word(1) << 63,
                                    0x7fffffffffffffffull,
                                    0x7ff0000000000000ull,
                                    0xfff0000000000000ull,
                                    0x7ff0000000001234ull,
                                    0xfff8000000001234ull};
            for (auto x : values)
                for (auto y : values)
                    CHECK(run(original, {x, y}) == run(code, {x, y}));
        }
    }
    Module m;
    auto& f = m.functions.emplace_back("guarded divide", Type::i64);
    auto y = f.parameter(0, Type::i64), x = f.constant(0, 42);
    auto yes = f.addBlock(), no = f.addBlock();
    f.branch(0, y, {yes}, {no});
    f.ret(yes, f.compute(yes, Op::SDIV, Type::i64, {x, y}));
    f.ret(no, x);
    CHECK(!selectValues(f));
    optimize(m, 2);
    CHECK(run(lower(m), {0}) == 42 && run(lower(m), {3}) == 14);
}

void returnedFields() {
    using enum Type;
    enum class Test { same, sharedField, pointerFields, differentOffset, differentValues, localValue, load };
    for (auto mode : {Test::same, Test::sharedField, Test::pointerFields, Test::differentOffset,
                      Test::differentValues, Test::localValue, Test::load}) {
        Module m;
        m.globals = {5, 7};
        auto& f = m.functions.emplace_back("return fields");
        const Id yes = f.addBlock(), no = f.addBlock();
        const Id condition = f.parameter(0, u64), base = f.parameter(0, pointer);
        const auto fieldType = mode == Test::pointerFields ? pointer : u64;
        const Id first = f.parameter(0, fieldType), second = f.parameter(0, fieldType);
        const Id one = f.constant(0, 1, u64), two = f.constant(0, 2, u64);
        f.branch(0, condition, {yes}, {no});
        for (Id arm : {yes, no}) {
            Id v = arm == yes ? first : second;
            if (mode == Test::localValue) v = first;
            if (mode == Test::load) v = f.emit(arm, {Kind::load, u64, 0, {base}});
            f.emit(arm, {Kind::store, unit, 0, {base, v}});
            const Id offset = mode == Test::differentOffset && arm == no ? two : one;
            const Id next = f.compute(arm, Op::ADD, pointer, {base, offset});
            if (mode == Test::sharedField) v = second;
            if (mode == Test::differentValues && arm == yes) v = one;
            if (mode == Test::localValue) v = next;
            f.emit(arm, {Kind::store, unit, 0, {next, v}});
            f.ret(arm);
        }
        const auto original = lower(m);
        const bool shouldSelect =
            mode == Test::same || mode == Test::sharedField || mode == Test::pointerFields;
        CHECK(selectValues(f) == shouldSelect);
        verify(m);
        if (!shouldSelect) continue;
        const auto selected = lower(m);
        CHECK(selected.code.size() < original.code.size());
        CHECK(std::ranges::count(selected.code, Op::SEL, &vm::Instruction::op) == 1);
        for (Word target : {0, 1, 31}) {
            for (Word flag : {0, 1, 23}) {
                for (const auto* program : {&original, &selected}) {
                    vm::Machine machine(*program, {.words = vm::globalBase + 31});
                    auto frame = machine.entryFrame();
                    frame[0] = flag;
                    frame[1] = target ? vm::globalBase + target - 1 : 0;
                    frame[2] = 41;
                    frame[3] = 73;
                    const auto result = machine.execute();
                    const Word chosen = flag ? 41 : 73;
                    if (target == 1) {
                        CHECK(result && machine.memory()[adventure::vm::globalBase] == chosen);
                        CHECK(machine.memory()[adventure::vm::globalBase + 1] ==
                              (mode == Test::sharedField ? 73 : chosen));
                    } else {
                        CHECK(result.fault == vm::Fault::address &&
                              machine.memory()[adventure::vm::globalBase] == 5);
                        // The second write may run off the end of memory.
                        if (target == 31) CHECK(machine.memory()[adventure::vm::globalBase + 30] == chosen);
                    }
                }
            }
        }
    }
}

// Two Boolean cells give each block only four input states. The budget
// comfortably exceeds every terminating path, even with unoptimized copies.
void randomGraphs() {
    auto outcome = [](const vm::Program& program, Word input) {
        vm::Machine machine(program, {.budget = 4096});
        machine.entryFrame()[1] = input;
        auto result = machine.execute();
        if (result.fault == vm::Fault::budget) return Word(2);
        CHECK(result && machine.entryFrame()[0] <= 1);
        return machine.entryFrame()[0];
    };
    std::mt19937 rng(0xadcc);
    for (int trial = 0; trial < 1024; ++trial) {
        Module m;
        auto& f = m.functions.emplace_back("generated CFG", Type::i64);
        constexpr Id count = 20;
        for (Id i = 0; i < count; ++i)
            f.addBlock();
        Id input = f.parameter(0, Type::i64), zero = f.constant(0, 0), one = f.constant(0, 1);
        f.jump(0, 1, {input, one});
        for (Id b = 1; b <= count; ++b) {
            Id x = f.parameter(b, Type::i64), y = f.parameter(b, Type::i64);
            if (rng() % 5 == 0) x = f.compute(b, Op::XOR, Type::i64, {x, one});
            Id values[] = {x, y, zero, one};
            auto edge = [&] { return Edge{Id(1 + rng() % count), {values[rng() % 4], values[rng() % 4]}}; };
            unsigned kind = rng() % 8;
            if (!kind)
                f.ret(b, x);
            else if (kind < 5) {
                auto e = edge();
                f.jump(b, e.block, std::move(e.arguments));
            } else {
                auto yes = edge();
                const Op ops[]{Op::EQ, Op::NE, Op::SLT, Op::SLE, Op::ULT, Op::ULE};
                Id cond = y;
                if (trial >= 512) {
                    Op op = ops[rng() % 6];
                    auto a = values[rng() % 4], z = values[rng() % 4];
                    cond = f.compute(b, op, Type::mask, {a, z});
                }
                f.branch(b, cond, std::move(yes), edge());
            }
        }
        auto original = lower(m, false);
        simplifyCFG(f);
        selectValues(f);
        verify(m);
        auto optimized = lower(m);
        for (Word x : {0, 1})
            CHECK(outcome(original, x) == outcome(optimized, x));
    }
}

void longChains() {
    Module m;
    auto& f = m.functions.emplace_back("long chains", Type::i64);
    Id tail = 0, value = f.parameter(0, Type::i64), one = f.constant(0, 1);
    constexpr Id length = 8000;
    for (Id i = 0; i < 2 * length; ++i) {
        Id next = f.addBlock();
        f.jump(tail, next, {value});
        value = f.parameter(next, Type::i64);
        if (i >= length) value = f.compute(next, Op::ADD, Type::i64, {value, one});
        tail = next;
    }
    f.ret(tail, value);
    compare(m, 1, [](auto program) {
        program.stackWords = 49000;
        vm::Machine machine(program, {.words = 50000, .maxInstructions = 50000});
        machine.entryFrame()[1] = 17;
        CHECK(machine.execute() && machine.entryFrame()[0] == length + 17);
    });
}

void repeatedTests() {
    Module m;
    auto& f = m.functions.emplace_back("long chain of tests", Type::i64);
    Id tail = 0, value = f.parameter(0, Type::i64), no = f.addBlock(), yes = f.addBlock();
    for (int i = 0; i < 2048; ++i) {
        Id next = f.addBlock();
        f.branch(tail, value, {next, {value}}, {no});
        value = f.parameter(next, Type::i64);
        tail = next;
    }
    f.branch(tail, value, {yes, {value}}, {no});
    f.ret(yes, f.parameter(yes, Type::i64));
    f.ret(no, f.constant(no, 1));
    compare(m, 3, [](auto program) {
        program.stackWords = 6144; // One slot per block parameter before folding.
        CHECK(run(program, {0}) == 1 && run(program, {12}) == 12);
    });
}
} // namespace

int main() {
    identicalArms();
    repeatedResultTest();
    distinctArms();
    escapingParameter();
    loopAndBreak();
    jumpCycle();
    conditionalEffects();
    shortCircuit();
    branchArguments();
    partialShortcut();
    edgeComparisons();
    relatedComparisons();
    retainedTests();
    mergedParameterInSuccessor();
    valueChoices();
    returnedFields();
    randomGraphs();
    longChains();
    repeatedTests();
    std::cout << "CFG cleanup checks passed\n";
}
