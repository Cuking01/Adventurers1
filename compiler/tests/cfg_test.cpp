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
        CHECK(machine.memory()[1] == 99);
    });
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
    for (int trial = 0; trial < 128; ++trial) {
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
                f.branch(b, y, std::move(yes), edge());
            }
        }
        auto original = lower(m, false);
        simplifyCFG(f);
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
    compare(m, 1, [](const auto& program) {
        vm::Machine machine(program, {.words = 50000, .maxInstructions = 50000});
        machine.entryFrame()[1] = 17;
        CHECK(machine.execute() && machine.entryFrame()[0] == length + 17);
    });
}
} // namespace

int main() {
    identicalArms();
    distinctArms();
    escapingParameter();
    loopAndBreak();
    jumpCycle();
    conditionalEffects();
    mergedParameterInSuccessor();
    randomGraphs();
    longChains();
    std::cout << "CFG cleanup checks passed\n";
}
