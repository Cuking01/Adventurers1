#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace advcc::ir;
namespace vm = adventure::vm;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
using enum Type;

std::size_t count(const Function& f, Kind kind = Kind::call) {
    std::size_t n = 0;
    for (Id b : CFG(f).order)
        for (Id id : f.blocks[b].code)
            n += f.nodes[id].kind == kind;
    return n;
}

Word run(const vm::Program& p, Word input) {
    vm::Machine machine(p);
    machine.entryFrame()[1] = input;
    CHECK(machine.execute());
    return machine.entryFrame()[0];
}

void checkInline(Module& m, bool change = true) {
    verify(m);
    const auto before = m.functions.size();
    std::vector<PassReport> reports;
    inlineCalls(m, reports);
    verify(m);
    CHECK(m.functions.size() == before);
    CHECK(!reports.empty() == change);
    for (const auto& r : reports)
        CHECK(r.pass == "inline");
}

vm::Program clean(Module& m) {
    std::vector<PassReport> reports;
    for (auto& f : m.functions)
        promote(f);
    simplify(m, reports);
    return lower(m);
}

void adjacentCalls() {
    Module m;
    auto& f = m.functions.emplace_back("driver", i64);
    Id x = f.parameter(0, i64);
    Id a = f.emit(0, {Kind::call, i64, 1, {x}});
    Id b = f.emit(0, {Kind::call, i64, 1, {a}});
    f.ret(0, f.compute(0, Op::ADD, i64, {a, b}));
    auto& g = m.functions.emplace_back("step", i64);
    Id input = g.parameter(0, i64);
    Id odd = g.addBlock(), even = g.addBlock();
    Id one = g.constant(0, 1);
    g.branch(0, g.compute(0, Op::AND, i64, {input, one}), {odd}, {even});
    g.ret(odd, g.compute(odd, Op::ADD, i64, {input, one}));
    g.ret(even, g.compute(even, Op::SUB, i64, {input, one}));
    g.addBlock(); // unreachable, deliberately lacks a terminator

    auto original = lower(m, false);
    checkInline(m);
    const auto& entry = m.functions[0];
    CHECK(!count(entry));
    CHECK(entry.nodes[a].kind == Kind::parameter && entry.nodes[b].kind == Kind::parameter);
    auto expanded = lower(m);
    auto optimized = clean(m);
    for (Word n : {Word{0}, Word{1}, Word{250}, ~Word{0}}) {
        Word expected = n + ((n & 1) ? n + 1 : n - 1);
        CHECK(run(original, n) == expected);
        CHECK(run(expanded, n) == expected);
        CHECK(run(optimized, n) == expected);
    }
}

// Compound case: inline a two-way return inside a loop, then inline that
// entire loop into its caller. The first call result also feeds the backedge.
void nestedCalls() {
    Module m;
    auto& f = m.functions.emplace_back("outer", i64);
    Id arg = f.parameter(0, i64);
    Id r = f.emit(0, {Kind::call, i64, 1, {arg}});
    f.ret(0, f.compute(0, Op::ADD, i64, {arg, r}));

    auto& g = m.functions.emplace_back("loop", i64);
    Id times = g.parameter(0, i64);
    Id header = g.addBlock(), body = g.addBlock(), done = g.addBlock();
    Id acc = g.parameter(header, i64), i = g.parameter(header, i64);
    g.jump(0, header, {g.constant(0, 0), times});
    g.branch(header, i, {body}, {done});
    Id next = g.emit(body, {Kind::call, i64, 2, {acc}});
    Id dec = g.compute(body, Op::SUB, i64, {i, g.constant(body, 1)});
    g.jump(body, header, {next, dec});
    g.ret(done, acc);

    auto& h = m.functions.emplace_back("step", i64);
    Id input = h.parameter(0, i64);
    Id hot = h.addBlock(), cold = h.addBlock();
    h.branch(0, input, {hot}, {cold});
    h.ret(hot, h.compute(hot, Op::ADD, i64, {input, h.constant(hot, 2)}));
    h.ret(cold, h.constant(cold, 1));

    auto original = lower(m, false);
    checkInline(m);
    CHECK(!count(m.functions[0]) && !count(m.functions[1]));
    auto expanded = lower(m);
    auto optimized = clean(m);
    for (Word n = 0; n <= 128; ++n) {
        Word expected = n ? 3 * n - 1 : 0;
        CHECK(run(original, n) == expected);
        CHECK(run(expanded, n) == expected);
        CHECK(run(optimized, n) == expected);
    }
}

void voidAndTrap() {
    Module m;
    m.globals = {10};
    m.systems = {{"draw", {}, i64}};
    auto& f = m.functions.emplace_back("run", i64);
    Id x = f.parameter(0, i64);
    f.emit(0, {Kind::call, unit, 1, {x}});
    Id address = f.emit(0, {Kind::global, pointer, 1});
    Id y = f.emit(0, {Kind::load, i64, 0, {address}});
    Id z = f.emit(0, {Kind::call, i64, 2, {y}});
    f.ret(0, f.compute(0, Op::ADD, i64, {y, z}));

    auto& g = m.functions.emplace_back("write");
    Id arg = g.parameter(0, i64), yes = g.addBlock(), no = g.addBlock();
    Id base = g.emit(0, {Kind::global, pointer, 1});
    g.branch(0, arg, {yes}, {no});
    Id draw = g.emit(yes, {Kind::system, i64, 0});
    g.emit(yes, {Kind::store, unit, 0, {base, draw}});
    g.ret(yes);
    g.emit(no, {Kind::store, unit, 0, {base, g.constant(no, 0)}});
    g.ret(no);

    auto& h = m.functions.emplace_back("guard", i64);
    Id v = h.parameter(0, i64), ok = h.addBlock(), bad = h.addBlock();
    h.branch(0, v, {ok}, {bad});
    h.ret(ok, v);
    h.blocks[bad].end = {End::trap, h.constant(bad, 42)};

    auto check = [](vm::Program p) {
        Word draws = 0;
        vm::Machine machine(std::move(p), {}, {{0, 1, 2, [&](auto, auto output) {
                                                    output[0] = ++draws;
                                                    return true;
                                                }}});
        machine.entryFrame()[1] = 1;
        CHECK(machine.execute() && machine.entryFrame()[0] == 2 && draws == 1);
        machine.entryFrame()[1] = 0;
        auto r = machine.execute();
        CHECK(r.fault == vm::Fault::trap && r.trapCode == 42 && draws == 1 && machine.memory()[1] == 0);
        machine.entryFrame()[1] = 1;
        CHECK(machine.execute() && machine.entryFrame()[0] == 4 && draws == 2);
    };
    check(lower(m, false));
    checkInline(m);
    CHECK(!count(m.functions[0]) && count(m.functions[0], Kind::system) == 1);
    check(lower(m));
    check(clean(m));
}

void indirect() {
    Module m;
    auto& f = m.functions.emplace_back("outer", i64);
    Id x = f.parameter(0, i64);
    Id addr = f.emit(0, {Kind::function, pointer, 2});
    f.ret(0, f.emit(0, {Kind::call, i64, 1, {addr, x}}));
    auto& g = m.functions.emplace_back("apply", i64);
    Id callback = g.parameter(0, pointer), arg = g.parameter(0, i64);
    g.ret(0, g.emit(0, {Kind::callIndirect, i64, 0, {callback, arg}}));
    auto& h = m.functions.emplace_back("triple", i64);
    Id input = h.parameter(0, i64);
    h.ret(0, h.compute(0, Op::MUL, i64, {input, h.constant(0, 3)}));

    CHECK(run(lower(m), 99) == 297);
    checkInline(m);
    CHECK(!count(m.functions[0]) && count(m.functions[0], Kind::callIndirect) == 1);
    CHECK(run(clean(m), 99) == 297);
}

void objects() {
    Module m;
    auto& f = m.functions.emplace_back("caller", i64);
    f.locals = 3;
    Id x = f.parameter(0, i64);
    Id saved = f.emit(0, {Kind::local, pointer, 1});
    f.emit(0, {Kind::store, unit, 0, {saved, f.constant(0, 10)}});
    Id first = f.emit(0, {Kind::call, i64, 1, {x}});
    Id second = f.emit(0, {Kind::call, i64, 1, {first}});
    Id after = f.emit(0, {Kind::load, i64, 0, {saved}});
    f.ret(0, f.compute(0, Op::ADD, i64, {second, after}));

    auto& g = m.functions.emplace_back("pair", i64);
    g.locals = 3;
    g.scalars = {2};
    Id n = g.parameter(0, i64);
    Id base = g.emit(0, {Kind::local, pointer, 0});
    Id one = g.constant(0, 1);
    Id next = g.compute(0, Op::ADD, pointer, {base, one});
    g.emit(0, {Kind::store, unit, 0, {next, n}});
    Id value = g.emit(0, {Kind::load, i64, 0, {next}});
    g.ret(0, g.compute(0, Op::ADD, i64, {value, one}));

    CHECK(run(lower(m), 8) == 20);
    checkInline(m);
    CHECK(!count(m.functions[0]) && m.functions[0].locals == 9);
    CHECK(m.functions[0].scalars == (std::vector<Index>{5, 8}));
    CHECK(run(lower(m), 8) == 20);
    CHECK(run(clean(m), 8) == 20);

    Module escape;
    auto& parent = escape.functions.emplace_back("caller", pointer);
    parent.ret(0, parent.emit(0, {Kind::call, pointer, 1, {}}));
    auto& child = escape.functions.emplace_back("escape", pointer);
    child.locals = 1;
    Id local = child.emit(0, {Kind::local, pointer, 0});
    child.ret(0, child.compute(0, Op::ADD, pointer, {local, child.constant(0, 0)}));
    checkInline(escape, false);
    CHECK(count(escape.functions[0]) == 1);
}

void recursion() {
    for (Id period : {1u, 2u}) {
        Module m;
        auto& entry = m.functions.emplace_back("entry", i64);
        entry.ret(0, entry.emit(0, {Kind::call, i64, 1, {entry.parameter(0, i64)}}));
        for (Id i = 0; i < period; ++i) {
            auto& f = m.functions.emplace_back("recursive", i64);
            Id n = f.parameter(0, i64);
            Id step = f.addBlock(), done = f.addBlock();
            f.branch(0, n, {step}, {done});
            Id less = f.compute(step, Op::SUB, i64, {n, f.constant(step, 1)});
            f.ret(step, f.emit(step, {Kind::call, i64, 1 + (i + 1) % period, {less}}));
            f.ret(done, f.constant(done, i));
        }
        checkInline(m, false);
        CHECK(run(lower(m), 35) == 35 % period);
    }
}

void growthLimit() {
    Module m;
    auto& f = m.functions.emplace_back("large", i64);
    Id x = f.parameter(0, i64);
    for (int i = 0; i < 500; ++i)
        x = f.emit(0, {Kind::call, i64, 1, {x}});
    f.ret(0, x);
    auto& g = m.functions.emplace_back("sum", i64);
    Id result = g.parameter(0, i64), one = g.constant(0, 1);
    for (int i = 0; i < 6; ++i)
        result = g.compute(0, Op::ADD, i64, {result, one});
    g.ret(0, result);
    checkInline(m);
    const auto& expanded = m.functions[0];
    CHECK(count(expanded) > 0 && count(expanded) < 500);
    CHECK(size(expanded) < 1000);
    CHECK(run(clean(m), 0) == 3000);
}
} // namespace

int main() {
    adjacentCalls();
    nestedCalls();
    voidAndTrap();
    indirect();
    objects();
    recursion();
    growthLimit();
    std::cout << "IR inlining checks passed\n";
}
