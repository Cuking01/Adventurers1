#include "advcc/ir.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <random>
#include <stdexcept>
#include <string>

using namespace advcc::ir;
namespace vm = adventure::vm;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
void scan() {
    Module m;
    auto& f = m.functions.emplace_back("add_chain", Type::i64);
    Id sum = f.parameter(0, Type::i64);
    const Id one = f.constant(0, 1);
    for (int k = 0; k < 1000; ++k)
        sum = f.compute(0, Op::ADD, Type::i64, {sum, one});
    f.ret(0, sum);
    // The dead block deliberately lacks a terminator.
    f.emit(f.addBlock(), {Kind::constant, Type::i64, 0});
    CHECK(lower(m, false).functions[0].slots >= 1000);
    const auto p = lower(m);
    CHECK(p.functions[0].slots <= 3);
    CHECK(p.extensions == 0 && p.code.size() == 1001);
    vm::Machine machine(p, {.words = 4, .budget = 1001});
    machine.entryFrame()[1] = 42;
    CHECK(machine.execute() && machine.entryFrame()[0] == 1042);

    f.locals = none - 1;
    try {
        lower(m);
        CHECK(false);
    } catch (const std::length_error&) {
    }
}

void carried(bool optimize) {
    Module m;
    auto& f = m.functions.emplace_back("invariant", Type::i64);
    const Id loop = f.addBlock(), body = f.addBlock(), exit = f.addBlock();
    const Id start = f.parameter(0, Type::i64);
    const Id one = f.constant(0, 1);
    const Id limit = f.compute(0, Op::ADD, Type::i64, {start, f.constant(0, 20)});
    f.jump(0, loop, {start, one});
    const Id index = f.parameter(loop, Type::i64), sum = f.parameter(loop, Type::i64);
    // limit is dead after this use on the linear trace, but live across the backedge.
    const Id more = f.compute(loop, Op::SLT, Type::mask, {index, limit});
    f.branch(loop, more, {body}, {exit});
    const Id next = f.compute(body, Op::ADD, Type::i64, {index, one});
    const Id total = f.compute(body, Op::ADD, Type::i64, {sum, index});
    f.jump(body, loop, {next, total});
    f.ret(exit, sum);
    vm::Machine machine(lower(m, optimize));
    for (Word i : {0, 1, 12, 77}) {
        machine.entryFrame()[1] = i;
        CHECK(machine.execute() && machine.entryFrame()[0] == 191 + 20 * i);
    }
}

// A self-edge permutes eight cells simultaneously. Both arms of a branch
// carry arguments, including repeated sources and independent cycles.
void permutations(bool optimize) {
    std::mt19937 gen(34);
    for (int round = 0; round < 60; ++round) {
        std::array<unsigned, 8> permutation{1, 0, 3, 2, 5, 6, 7, 4};
        if (round) std::shuffle(permutation.begin(), permutation.end(), gen);
        if (round % 2)
            for (unsigned i = 0; i < 3; ++i)
                permutation[i] = gen() % 8;
        Module m;
        auto& f = m.functions.emplace_back("parallel_copy");
        const Id head = f.addBlock(), out = f.addBlock();
        const Id one = f.constant(0, 1);
        std::vector<Id> initial, state, shuffled;
        for (unsigned i = 0; i < 8; ++i) {
            initial.push_back(f.constant(0, 10 + i));
            state.push_back(f.parameter(head, Type::i64));
        }
        for (unsigned pos : permutation)
            shuffled.push_back(state[pos]);
        const Id count = f.parameter(head, Type::i64);
        initial.push_back(f.parameter(0, Type::i64));
        f.jump(0, head, initial);
        shuffled.push_back(f.compute(head, Op::SUB, Type::i64, {count, one}));
        f.branch(head, count, {head, shuffled}, {out, state});
        for (unsigned i = 0; i < 8; ++i) {
            const Id item = f.parameter(out, Type::i64);
            const Id ptr = f.emit(out, {Kind::global, Type::pointer, i + 1});
            f.emit(out, {Kind::store, Type::unit, 0, {ptr, item}});
        }
        f.ret(out);
        m.globals.resize(8);
        vm::Machine machine(lower(m, optimize));
        for (unsigned iterations : {0, 1, 2, 7}) {
            machine.entryFrame()[0] = iterations;
            CHECK(machine.execute());
            for (unsigned i = 0; i < 8; ++i) {
                unsigned from = i;
                for (unsigned j = 0; j < iterations; ++j)
                    from = permutation[from];
                CHECK(machine.memory()[i + 1] == 10 + from);
            }
        }
    }
}

void edgeChoice(bool optimize) {
    Module m;
    auto& f = m.functions.emplace_back("choice", Type::i64);
    const Id join = f.addBlock();
    const Id arg = f.parameter(0, Type::i64);
    const Id yes = f.constant(0, 123), no = f.constant(0, 456);
    f.branch(0, arg, {join, {yes}}, {join, {no}});
    f.ret(join, f.parameter(join, Type::i64));
    vm::Machine machine(lower(m, optimize));
    for (Word x : {0, 1, 0}) {
        machine.entryFrame()[1] = x;
        CHECK(machine.execute() && machine.entryFrame()[0] == (x ? 123 : 456));
    }
}

void recursive(bool optimize) {
    Module m;
    auto& f = m.functions.emplace_back("factorial", Type::i64);
    const Id recur = f.addBlock(), done = f.addBlock();
    const Id n = f.parameter(0, Type::i64);
    const Id one = f.constant(0, 1);
    f.branch(0, n, {recur}, {done});
    const Id prior = f.compute(recur, Op::SUB, Type::i64, {n, one});
    const Id r = f.emit(recur, {Kind::call, Type::i64, 0, {prior}});
    f.ret(recur, f.compute(recur, Op::MUL, Type::i64, {r, n}));
    f.ret(done, one);
    auto& invoke = m.functions.emplace_back("apply", Type::i64);
    const Id arg = invoke.parameter(0, Type::i64);
    const Id ptr = invoke.emit(0, {Kind::function, Type::pointer, 0});
    const Id first = invoke.emit(0, {Kind::callIndirect, Type::i64, 0, {ptr, arg}});
    const Id second = invoke.emit(0, {Kind::call, Type::i64, 0, {arg}});
    invoke.ret(0, invoke.compute(0, Op::ADD, Type::i64, {first, second}));
    m.entry = 1;
    const auto p = lower(m, optimize);
    CHECK(p.entry == 1);
    vm::Machine machine(p);
    machine.entryFrame()[1] = 7;
    CHECK(machine.execute() && machine.entryFrame()[0] == 10080);
    vm::Machine tiny(p, {.words = 45});
    tiny.entryFrame()[1] = 50;
    CHECK(tiny.execute().fault == vm::Fault::stack);
}

void memory(bool optimize) {
    Module m;
    m.globals = {9};
    m.systems = {{"query", {Type::i64, Type::i64}, Type::i64}, {"trace", {Type::i64}, Type::unit}};
    auto& f = m.functions.emplace_back("pointers", Type::i64);
    f.locals = 2;
    const auto first = f.emit(0, {Kind::local, Type::pointer, 0});
    const auto second = f.emit(0, {Kind::local, Type::pointer, 1});
    const auto global = f.emit(0, {Kind::global, Type::pointer, 1});
    const auto other = f.compute(0, Op::ADD, Type::pointer, {first, f.constant(0, 1)});
    const auto initial = f.emit(0, {Kind::load, Type::i64, 0, {global}});
    f.emit(0, {Kind::store, Type::unit, 0, {first, initial}});
    f.emit(0, {Kind::store, Type::unit, 0, {other, f.constant(0, 42)}});
    f.emit(0, {Kind::call, Type::unit, 1, {second}});
    const auto loaded = f.emit(0, {Kind::load, Type::i64, 0, {other}});
    const auto result = f.emit(0, {Kind::system, Type::i64, 0, {loaded, initial}});
    f.emit(0, {Kind::store, Type::unit, 0, {global, result}});
    f.emit(0, {Kind::system, Type::unit, 1, {result}});
    const auto old = f.emit(0, {Kind::load, Type::i64, 0, {first}});
    f.ret(0, f.compute(0, Op::ADD, Type::i64, {old, result}));
    auto& g = m.functions.emplace_back("bump");
    const Id ptr = g.parameter(0, Type::pointer);
    const Id cell = g.emit(0, {Kind::load, Type::i64, 0, {ptr}});
    const Id inc = g.compute(0, Op::ADD, Type::i64, {cell, g.constant(0, 1)});
    g.emit(0, {Kind::store, Type::unit, 0, {ptr, inc}});
    g.ret(0);
    Word traced{};
    vm::Machine machine(lower(m, optimize), {},
                        {
                            {2, 1, 5,
                             [](auto a, auto b) {
                                 b[0] = a[0] + a[1];
                                 return true;
                             }},
                            {1, 0, 1,
                             [&](auto a, auto) {
                                 traced = a[0];
                                 return true;
                             }},
                        });
    CHECK(machine.execute() && machine.entryFrame()[0] == 61 && traced == 52 && machine.memory()[1] == 52);
    CHECK(machine.execute() && machine.entryFrame()[0] == 147 && traced == 95 && machine.memory()[1] == 95);
}

void extensions(bool optimize) {
    Module m;
    auto& f = m.functions.emplace_back("extensions", Type::i64);
    const auto fp = f.constant(0, std::bit_cast<Word>(-4.0), Type::f64);
    const auto pos = f.compute(0, Op::FABS, Type::f64, {fp});
    const auto root = f.compute(0, Op::FSQRT, Type::f64, {pos});
    const auto n = f.compute(0, Op::F2I, Type::i64, {root});
    const auto a = f.constant(0, 6);
    f.ret(0, f.compute(0, Op::LOP3, Type::i64, {n, a, a}, 0xf0));
    const auto p = lower(m, optimize);
    CHECK(p.extensions == vm::allExtensions);
    vm::Machine machine(p);
    CHECK(machine.execute() && machine.entryFrame()[0] == 2);
}

void faults(bool optimize) {
    for (Word address : {Word(0), Word(1) << 32, ~Word(0)}) {
        Module m;
        auto& f = m.functions.emplace_back("bad_ptr");
        const auto ptr = f.constant(0, address, Type::pointer);
        f.emit(0, {Kind::store, Type::unit, 0, {ptr, f.constant(0, 17)}});
        f.ret(0);
        vm::Machine machine(lower(m, optimize));
        CHECK(machine.execute().fault == vm::Fault::address);
    }
    Module m;
    auto& f = m.functions.emplace_back("halt");
    const auto code = f.constant(0, ~Word(0));
    f.blocks.front().end = {End::trap, code};
    auto r = vm::Machine(lower(m, optimize)).execute();
    CHECK(r.fault == vm::Fault::trap && r.trapCode == ~Word(0));
}
} // namespace

int main() {
    scan();
    for (bool optimize : {false, true}) {
        carried(optimize);
        permutations(optimize);
        edgeChoice(optimize);
        recursive(optimize);
        memory(optimize);
        extensions(optimize);
        faults(optimize);
    }
}
