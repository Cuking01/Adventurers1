#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "sys_probe.hpp"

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

bool ran(const std::vector<PassReport>& reports, const char* pass) {
    return std::ranges::any_of(reports, [&](const PassReport& r) { return r.pass == pass; });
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
    Id draw = probes::emit(g, yes, i64, 0);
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
        vm::Machine machine(std::move(p), {}, {probes::handler(0, 2, [&](auto, auto output) {
                                output[0] = ++draws;
                                return true;
                            })});
        machine.entryFrame()[1] = 1;
        CHECK(machine.execute() && machine.entryFrame()[0] == 2 && draws == 1);
        machine.entryFrame()[1] = 0;
        auto r = machine.execute();
        CHECK(r.fault == vm::Fault::trap && r.trapCode == 42 && draws == 1 &&
              machine.memory()[adventure::vm::globalBase] == 0);
        CHECK(machine.execute().fault == vm::Fault::trap && draws == 1);
    };
    check(lower(m, false));
    checkInline(m);
    CHECK(!count(m.functions[0]) && count(m.functions[0], Kind::system) == 1);
    check(lower(m));
    check(clean(m));
}

void literalPath() {
    Module m;
    auto& f = m.functions.emplace_back("tags", u64);
    f.locals = 8;
    auto tag = f.parameter(0, u64);
    auto frame = f.emit(0, {Kind::local, pointer});
    auto invoke = [&](Id size) {
        f.emit(0, {Kind::call, unit, 1, {frame, size}});
        return f.emit(0, {Kind::load, u64, 0, {frame}});
    };
    Id a = invoke(f.constant(0, 1, u64));
    Id b = invoke(tag);
    Id c = invoke(f.constant(0, 9, u64));
    f.ret(0, f.compute(0, Op::IADD3, u64, {a, b, c}));

    // The small case is cheaper than a call. The large one and the
    // unknown path should still share the body.
    auto& g = m.functions.emplace_back("initialize", unit);
    auto dest = g.parameter(0, pointer), n = g.parameter(0, u64);
    auto small = g.addBlock(), large = g.addBlock();
    auto two = g.constant(0, 2, u64);
    g.branch(0, g.compute(0, Op::ULE, mask, {n, two}), {small}, {large});
    g.emit(small, {Kind::store, unit, 0, {dest, n}});
    g.ret(small);
    for (Word i = 0; i < 8; ++i) {
        auto offset = g.constant(large, i, u64);
        auto cell = g.compute(large, Op::ADD, pointer, {dest, offset});
        auto value = g.compute(large, Op::SUB, u64, {offset, n});
        g.emit(large, {Kind::store, unit, 0, {cell, value}});
    }
    g.ret(large);
    auto before = lower(m, false);
    auto reports = optimize(m, 2);
    CHECK(ran(reports, "leaf-inline") && count(m.functions[0]) == 2);
    auto after = lower(m);
    for (Word i : {0u, 1u, 2u, 3u, 9u}) {
        const Word expected = 1 + (i <= 2 ? i : -i) - 9;
        CHECK(run(before, i) == expected);
        CHECK(run(after, i) == expected);
    }
}

void constructAfterFolding() {
    // A one-word copy inside an initializer becomes a straight line only
    // after folding its loop. A possibly aliasing source still observes the
    // initial zeros. A bad source faults before the final tag is stored.
    Module m;
    m.globals = {7, 9, 27};
    auto& f = m.functions.emplace_back("twice", u64);
    auto dest = f.parameter(0, pointer), source = f.parameter(0, pointer);
    for (int i = 0; i < 2; ++i)
        f.emit(0, {Kind::call, unit, 1, {dest, source}});
    auto cell = f.compute(0, Op::ADD, pointer, {dest, f.constant(0, 1, u64)});
    f.ret(0, f.emit(0, {Kind::load, u64, 0, {cell}}));

    auto& g = m.functions.emplace_back("construct", unit);
    auto out = g.parameter(0, pointer), input = g.parameter(0, pointer);
    auto head = g.addBlock(), body = g.addBlock(), done = g.addBlock();
    auto zero = g.constant(0, 0, u64), one = g.constant(0, 1, u64);
    g.emit(0, {Kind::store, unit, 0, {out, zero}});
    auto payload = g.compute(0, Op::ADD, pointer, {out, one});
    g.emit(0, {Kind::store, unit, 0, {payload, zero}});
    g.jump(0, head, {zero});
    auto i = g.parameter(head, u64);
    g.branch(head, g.compute(head, Op::ULT, mask, {i, one}), {body}, {done});
    auto from = g.compute(body, Op::ADD, pointer, {input, i});
    auto to = g.compute(body, Op::ADD, pointer, {payload, i});
    auto value = g.emit(body, {Kind::load, u64, 0, {from}});
    g.emit(body, {Kind::store, unit, 0, {to, value}});
    g.jump(body, head, {g.compute(body, Op::ADD, u64, {i, one})});
    g.emit(done, {Kind::store, unit, 0, {out, one}});
    g.ret(done);

    auto before = lower(m, false);
    auto reports = optimize(m, 2);
    CHECK(ran(reports, "leaf-inline") && !count(m.functions[0]));
    auto after = lower(m);
    for (auto program : {&before, &after}) {
        for (Word address : {0u, vm::globalBase, vm::globalBase + 1, vm::globalBase + 2}) {
            vm::Machine machine(*program);
            auto frame = machine.entryFrame();
            frame[1] = vm::globalBase;
            frame[2] = address;
            auto result = machine.execute();
            if (!address) {
                CHECK(result.fault == vm::Fault::address);
                CHECK(!machine.memory()[vm::globalBase] && !machine.memory()[vm::globalBase + 1]);
            } else {
                CHECK(result && frame[0] == (address == vm::globalBase + 2 ? 27u : 0u));
                CHECK(machine.memory()[vm::globalBase] == 1);
            }
        }
    }
}

void smallAfterFolding() {
    // Two uses keep the original counted copy above the normal inline
    // limit. Once the loop goes away the helper is no larger than a call.
    Module m;
    m.globals = {0, 0};
    auto& f = m.functions.emplace_back("twice", u64);
    Id target = f.parameter(0, pointer);
    Id data = f.emit(0, {Kind::global, pointer, 1});
    Id code = f.constant(0, 0, u64);
    Id a = f.emit(0, {Kind::call, u64, 1, {code, data, target}});
    Id b = f.emit(0, {Kind::call, u64, 1, {code, data, target}});
    f.ret(0, f.compute(0, Op::ADD, u64, {a, b}));

    auto& g = m.functions.emplace_back("checked copy", u64);
    Id number = g.parameter(0, u64), source = g.parameter(0, pointer), dest = g.parameter(0, pointer);
    Id head = g.addBlock(), body = g.addBlock(), done = g.addBlock();
    Id zero = g.constant(0, 0, u64), one = g.constant(0, 1, u64);
    Id result = g.emit(0, {Kind::system, u64, 0, {number, source, one}});
    g.branch(0, g.compute(0, Op::EQ, mask, {result, zero}), {head, {zero}}, {done});
    Id i = g.parameter(head, u64);
    Id test = g.compute(head, Op::ULT, mask, {i, one});
    g.branch(head, g.compute(head, Op::NEG, u64, {test}), {body}, {done});
    Id from = g.compute(body, Op::ADD, pointer, {source, i});
    Id to = g.compute(body, Op::ADD, pointer, {dest, i});
    Id value = g.emit(body, {Kind::load, u64, 0, {from}});
    g.emit(body, {Kind::store, unit, 0, {to, value}});
    g.jump(body, head, {g.compute(body, Op::ADD, u64, {i, one})});
    g.ret(done, result);

    auto before = lower(m, false);
    auto reports = optimize(m, 2);
    CHECK(ran(reports, "leaf-inline"));
    CHECK(!count(m.functions[0]) && count(m.functions[0], Kind::system) == 2);
    auto after = lower(m);
    for (auto p : {&before, &after}) {
        for (int mode = 0; mode < 3; ++mode) {
            Word calls = 0;
            vm::Machine machine(*p, {}, {probes::handler(1, 7, [&](auto in, auto out) {
                                    CHECK(in[0] == calls);
                                    in[0] = ++calls;
                                    out[0] = mode == 1 || calls == 2;
                                    return true;
                                })});
            machine.entryFrame()[1] = mode == 0 ? vm::globalBase + 1 : 0;
            auto status = machine.execute();
            if (mode == 2) {
                CHECK(status.fault == vm::Fault::address && calls == 1);
            } else {
                CHECK(status && calls == 2 && machine.entryFrame()[0] == Word(1 + mode));
                CHECK(machine.memory()[vm::globalBase + 1] == Word(1 - mode));
            }
        }
    }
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
    auto optimized = m;
    const auto reports = optimize(optimized, 2);
    CHECK(ran(reports, "direct") && ran(reports, "inline"));
    CHECK(!count(optimized.functions[0], Kind::callIndirect) && !count(optimized.functions[0]));
    CHECK(run(lower(optimized), 99) == 297);
    checkInline(m);
    CHECK(!count(m.functions[0]) && count(m.functions[0], Kind::callIndirect) == 1);
    CHECK(run(clean(m), 99) == 297);
}

void targetMerge() {
    // The first call sees triple. On the next iteration a different symbol
    // may reach the block parameter. A provisional first target cannot be
    // used for rewriting until all the backedges have contributed.
    for (bool varying : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("dispatch", i64);
        Id n = f.parameter(0, i64);
        Id loop = f.addBlock(), body = f.addBlock(), done = f.addBlock();
        Id initial = f.emit(0, {Kind::function, pointer, 1});
        f.jump(0, loop, {n, initial, f.constant(0, 1)});
        Id i = f.parameter(loop, i64), target = f.parameter(loop, pointer), acc = f.parameter(loop, i64);
        f.branch(loop, i, {body}, {done});
        Id applied = f.emit(body, {Kind::callIndirect, i64, 0, {target, acc}});
        Id one = f.constant(body, 1);
        Id left = f.compute(body, Op::SUB, i64, {i, one});
        Id addr = f.emit(body, {Kind::function, pointer, varying ? 2u : 1u});
        Id bits = f.compute(body, Op::MOV, u64, {addr});
        Id again = f.compute(body, Op::MOV, pointer, {bits});
        Id odd = f.compute(body, Op::AND, i64, {i, one});
        Id choose = f.compute(body, Op::SEL, pointer, {odd, again, target});
        f.jump(body, loop, {left, choose, applied});
        f.ret(done, acc);
        for (int factor : {3, 5}) {
            auto& callee = m.functions.emplace_back("scale", i64);
            Id x = callee.parameter(0, i64);
            callee.ret(0, callee.compute(0, Op::MUL, i64, {x, callee.constant(0, factor)}));
        }
        auto base = lower(m, false);
        auto o1 = m;
        optimize(o1, 1);
        CHECK(count(o1.functions.front(), Kind::callIndirect) == 1);
        auto reports = optimize(m, 2);
        CHECK(ran(reports, "direct") != varying);
        CHECK(count(m.functions.front(), Kind::callIndirect) == varying);
        CHECK(!count(m.functions.front()));
        auto optimized = lower(m);
        for (Word n = 0; n < 32; ++n)
            CHECK(run(base, n) == run(optimized, n));
    }
}

void keepIndirect() {
    enum Case { numeric, null, invalid, arity, argument, result, noResult };
    for (auto scenario : {numeric, null, invalid, arity, argument, result, noResult}) {
        Module m;
        m.globals = {0};
        auto& f = m.functions.emplace_back("unknown ABI", u64);
        Id x = f.parameter(0, u64);
        Id callback = scenario <= invalid ? f.constant(0,
                                                       scenario == numeric ? 2
                                                       : scenario == null  ? 0
                                                                           : ~Word(0),
                                                       pointer)
                                          : f.emit(0, {Kind::function, pointer, 1});
        Id addr = f.emit(0, {Kind::global, pointer, 1});
        f.emit(0, {Kind::store, unit, 0, {addr, x}});
        std::vector<Id> args{callback, x};
        if (scenario == arity) args.push_back(x);
        Id call = f.emit(0, {Kind::callIndirect, scenario == noResult ? unit : u64, 0, args});
        f.ret(0, scenario == noResult ? x : call);
        auto& g = m.functions.emplace_back("identity", scenario == result ? i64 : u64);
        Id p = g.parameter(0, scenario == argument ? i64 : g.result);
        g.ret(0, g.compute(0, Op::MOV, g.result, {p}));

        auto original = lower(m, false);
        CHECK(!ran(optimize(m, 2), "direct"));
        CHECK(count(m.functions.front(), Kind::callIndirect) == 1);
        auto optimized = lower(m);
        CHECK(std::ranges::count(optimized.code, Op::CALLR, &vm::Instruction::op) == 1);
        for (const auto* program : {&original, &optimized}) {
            vm::Machine machine(*program);
            machine.entryFrame()[1] = 47;
            auto r = machine.execute();
            CHECK(machine.memory()[adventure::vm::globalBase] == 47);
            if (scenario == null || scenario == invalid)
                CHECK(r.fault == vm::Fault::functionPointer);
            else
                CHECK(r && machine.entryFrame()[0] == 47);
        }
    }
}

void storedCallbacks() {
    for (bool clobber : {false, true}) {
        Module m;
        m.globals = {3, 0};
        auto& f = m.functions.emplace_back("stored callback", i64);
        Id alias = f.parameter(0, pointer);
        Id addr = f.emit(0, {Kind::global, pointer, 1});
        Id first = f.emit(0, {Kind::function, pointer, 1});
        f.emit(0, {Kind::store, unit, 0, {addr, first}});
        if (clobber) {
            Id other = f.emit(0, {Kind::function, pointer, 2});
            f.emit(0, {Kind::store, unit, 0, {alias, other}});
        }
        Id callback = f.emit(0, {Kind::load, pointer, 0, {addr}});
        f.ret(0, f.emit(0, {Kind::callIndirect, i64, 0, {callback}}));
        for (Word result : {11, 22}) {
            auto& g = m.functions.emplace_back("read", i64);
            g.ret(0, g.constant(0, result));
        }
        auto reports = optimize(m, 2);
        CHECK(ran(reports, "direct") != clobber);
        auto program = lower(m);
        CHECK(run(program, vm::globalBase) == (clobber ? 22 : 11));
        CHECK(run(program, vm::globalBase + 1) == 11);
        if (clobber) {
            vm::Machine machine(program);
            CHECK(machine.execute().fault == vm::Fault::address &&
                  machine.memory()[adventure::vm::globalBase] == 2);
        }
    }
}

void selectCallback() {
    // A constant input selects one of two functions only after the first
    // expansion and simplification of the wrapper.
    Module m;
    auto& f = m.functions.emplace_back("caller", i64);
    Id x = f.parameter(0, i64), one = f.constant(0, 1);
    f.ret(0, f.emit(0, {Kind::call, i64, 1, {one, x}}));
    auto& g = m.functions.emplace_back("select", i64);
    Id test = g.parameter(0, i64), value = g.parameter(0, i64);
    Id a = g.emit(0, {Kind::function, pointer, 2}), b = g.emit(0, {Kind::function, pointer, 3});
    Id callback = g.compute(0, Op::SEL, pointer, {test, a, b});
    g.ret(0, g.emit(0, {Kind::callIndirect, i64, 0, {callback, value}}));
    for (auto op : {Op::ADD, Op::SUB}) {
        auto& h = m.functions.emplace_back("shift", i64);
        Id input = h.parameter(0, i64);
        h.ret(0, h.compute(0, op, i64, {input, h.constant(0, 1)}));
    }
    CHECK(ran(optimize(m, 2), "direct"));
    CHECK(!count(m.functions[0], Kind::callIndirect) && !count(m.functions[0]));
    CHECK(count(m.functions[1], Kind::callIndirect) == 1);
    CHECK(run(lower(m), 92) == 93);
}

void callbackGrowth() {
    // First expand a wrapper, then discover eight independent calls. The
    // wrapper already consumed part of the caller's work budget.
    Module m;
    auto& f = m.functions.emplace_back("caller", i64);
    Id arg = f.parameter(0, i64), target = f.emit(0, {Kind::function, pointer, 2});
    f.ret(0, f.emit(0, {Kind::call, i64, 1, {target, arg}}));
    auto& g = m.functions.emplace_back("apply", i64);
    Id callback = g.parameter(0, pointer), value = g.parameter(0, i64);
    for (unsigned i = 0; i < 8; ++i)
        value = g.emit(0, {Kind::callIndirect, i64, 0, {callback, value}});
    g.ret(0, value);
    auto& h = m.functions.emplace_back("step", i64);
    Id sum = h.parameter(0, i64), one = h.constant(0, 1);
    for (unsigned i = 0; i < 6; ++i)
        sum = h.compute(0, Op::ADD, i64, {sum, one});
    h.ret(0, sum);
    auto reports = optimize(m, 2);
    CHECK(ran(reports, "direct") && !count(m.functions[0], Kind::callIndirect));
    // Of 128 work units, 27 went to apply, leaving room for four step bodies
    // at 21 units each. A fresh second budget would admit six.
    CHECK(count(m.functions[0]) == 4);
    CHECK(run(lower(m), 41) == 89);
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
        CHECK(ran(optimize(m, 2), "tail") == (period == 1));
        CHECK(run(lower(m), 35) == 35 % period);
    }
}

void tailArguments() {
    Module m;
    auto& f = m.functions.emplace_back("shuffle", u64);
    Id n = f.parameter(0, u64), a = f.parameter(0, u64), b = f.parameter(0, u64);
    Id step = f.addBlock(), odd = f.addBlock(), even = f.addBlock(), out = f.addBlock();
    Id base = f.compute(0, Op::SUB, u64, {a, b});
    f.branch(0, n, {step}, {out, {base}});
    Id one = f.constant(step, 1, u64), next = f.compute(step, Op::SUB, u64, {n, one});
    f.branch(step, f.compute(step, Op::AND, u64, {n, one}), {odd}, {even});
    Id callback = f.emit(odd, {Kind::function, pointer, 0});
    Id recurse = f.emit(odd, {Kind::callIndirect, u64, 0, {callback, next, b, a}});
    f.jump(odd, out, {recurse});
    Id sum = f.compute(even, Op::ADD, u64, {a, b});
    f.ret(even, f.emit(even, {Kind::call, u64, 0, {next, b, sum}}));
    f.ret(out, f.parameter(out, u64));

    auto original = lower(m, false);
    auto reports = optimize(m, 2);
    CHECK(ran(reports, "direct") && ran(reports, "tail"));
    CHECK(!count(f) && !count(f, Kind::callIndirect));
    auto optimized = lower(m);
    auto check = [](vm::Machine& machine, Word n) {
        auto frame = machine.entryFrame();
        frame[1] = n;
        Word a = frame[2] = 53, b = frame[3] = 7;
        for (; n; --n) {
            if (!(n & 1)) a += b;
            std::swap(a, b);
        }
        CHECK(machine.execute() && frame[0] == a - b);
    };
    original.stackWords = 4096; // 128 nested frames before tail-call elimination.
    vm::Machine plain(original), tight(optimized, {.words = vm::globalBase + 31});
    for (Word n = 0; n < 128; ++n) {
        check(plain, n);
        check(tight, n);
    }
    check(tight, 4000);
}

// A bit-preserving copy through another IR type hides the return from the
// initial pass. The retry must still check all operations in the function.
void forwardedTail() {
    enum class Extra { none, raw, store, system, divide, convert, trap };
    for (auto extra :
         {Extra::none, Extra::raw, Extra::store, Extra::system, Extra::divide, Extra::convert, Extra::trap}) {
        Module m;
        m.globals = {0};
        auto& f = m.functions.emplace_back("forward", u64);
        Id n = f.parameter(0, u64), a = f.parameter(0, u64), b = f.parameter(0, u64);
        Id step = f.addBlock(), done = f.addBlock();
        f.branch(0, n, {step}, {done});
        f.ret(done, a);
        switch (extra) {
        case Extra::none:
            break;
        case Extra::raw:
            f.emit(step, {Kind::load, u64, 0, {f.compute(step, Op::MOV, pointer, {a})}});
            break;
        case Extra::store: {
            Id addr = f.emit(step, {Kind::global, pointer, 1});
            f.emit(step, {Kind::store, unit, 0, {addr, n}});
            break;
        }
        case Extra::system:
            probes::emit(f, step, unit, 0, {n});
            break;
        case Extra::divide:
            f.compute(step, Op::UDIV, u64, {n, b});
            break;
        case Extra::convert:
            f.compute(step, Op::F2U, u64, {f.compute(step, Op::MOV, f64, {a})});
            break;
        case Extra::trap: {
            Id trap = f.addBlock(), go = f.addBlock();
            f.branch(step, b, {go}, {trap});
            f.blocks[trap].end = {End::trap, n};
            step = go;
            break;
        }
        }
        Id next = f.compute(step, Op::SUB, u64, {n, f.constant(step, 1)});
        Id call = f.emit(step, {Kind::call, u64, 0, {next, b, a}});
        Id bits = f.compute(step, Op::MOV, i64, {call});
        f.ret(step, f.compute(step, Op::MOV, u64, {bits}));
        auto original = lower(m, false);
        original.stackWords = 4096; // Recursive reference path with 128 calls.
        bool loop = extra == Extra::none;
        CHECK(ran(optimize(m, 2), "tail") == loop);
        CHECK(count(f) == (loop ? 0u : 1u));
        auto optimized = lower(m);
        for (auto* program : {&original, &optimized}) {
            std::vector<Word> trace;
            vm::Machine machine(*program,
                                {.words = loop && program == &optimized ? vm::globalBase + 31 : 8192u},
                                {probes::handler(1, 1, [&](auto in, auto) {
                                    trace.push_back(in[0]);
                                    return in[0] != 2;
                                })});
            auto frame = machine.entryFrame();
            frame[1] = 0;
            frame[2] = ~Word(0);
            frame[3] = 0;
            CHECK(machine.execute() && frame[0] == ~Word(0) && trace.empty() &&
                  !machine.memory()[adventure::vm::globalBase]);
            frame[1] = 5;
            auto result = machine.execute();
            switch (extra) {
            case Extra::none:
                CHECK(result && frame[0] == 0);
                frame[1] = program == &optimized ? 4000 : 128;
                CHECK(machine.execute() && frame[0] == ~Word(0));
                break;
            case Extra::raw:
                CHECK(result.fault == vm::Fault::address);
                break;
            case Extra::store:
                CHECK(result && frame[0] == 0 && machine.memory()[adventure::vm::globalBase] == 1);
                break;
            case Extra::system:
                CHECK(result.fault == vm::Fault::system && (trace == std::vector<Word>{5, 4, 3, 2}));
                break;
            case Extra::divide:
                CHECK(result.fault == vm::Fault::divideByZero);
                break;
            case Extra::convert:
                CHECK(result.fault == vm::Fault::conversion);
                break;
            case Extra::trap:
                CHECK(result.fault == vm::Fault::trap && result.trapCode == 5);
                break;
            }
        }
    }
}

void voidTail() {
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("write sequence");
    Id n = f.parameter(0, u64), step = f.addBlock(), done = f.addBlock();
    f.branch(0, n, {step}, {done});
    Id addr = f.emit(step, {Kind::global, pointer, 1});
    f.emit(step, {Kind::store, unit, 0, {addr, n}});
    f.emit(step, {Kind::system, u64, 0, {f.constant(step, 0, u64), addr, f.constant(step, 1, u64)}});
    Id dec = f.compute(step, Op::SUB, u64, {n, f.constant(step, 1)});
    f.emit(step, {Kind::call, unit, 0, {dec}});
    f.ret(step);
    f.ret(done);
    auto original = lower(m, false);
    CHECK(ran(optimize(m, 2), "tail") && !count(f));
    auto optimized = lower(m);
    for (auto* program : {&original, &optimized}) {
        std::vector<Word> trace;
        vm::Machine machine(*program, {}, {probes::handler(1, 2, [&](auto in, auto) {
            trace.push_back(in[0]);
            return in[0] != 2;
        })});
        machine.entryFrame()[0] = 5;
        CHECK(machine.execute().fault == vm::Fault::system &&
              machine.memory()[adventure::vm::globalBase] == 2);
        CHECK(trace == (std::vector<Word>{5, 4, 3, 2}));
        CHECK(machine.execute().fault == vm::Fault::system && trace.size() == 4);
    }
}

void rejectTail() {
    // The recursive callee must see the caller's still-live local object.
    Module m;
    auto& f = m.functions.emplace_back("escape", u64);
    f.locals = 1;
    Id n = f.parameter(0, u64), prev = f.parameter(0, pointer);
    Id step = f.addBlock(), done = f.addBlock();
    Id here = f.emit(0, {Kind::local, pointer});
    f.emit(0, {Kind::store, unit, 0, {here, n}});
    f.branch(0, n, {step}, {done});
    Id next = f.compute(step, Op::SUB, u64, {n, f.constant(step, 1)});
    f.ret(step, f.emit(step, {Kind::call, u64, 0, {next, here}}));
    f.ret(done, f.emit(done, {Kind::load, u64, 0, {prev}}));
    CHECK(!ran(optimize(m, 2), "tail") && count(f) == 1);
    CHECK(run(lower(m), 12) == 1);

    // The helper exposes a self-call when inlined. Rebuild the call graph
    // and keep the call because the caller still adds one after its return.
    Module nonTail;
    auto& a = nonTail.functions.emplace_back("plus one", i64);
    Id x = a.parameter(0, i64), yes = a.addBlock(), no = a.addBlock();
    a.branch(0, x, {yes}, {no});
    Id dec = a.compute(yes, Op::SUB, i64, {x, a.constant(yes, 1)});
    Id fn = a.emit(yes, {Kind::function, pointer, 0});
    Id call = a.emit(yes, {Kind::call, i64, 1, {fn, dec}});
    a.ret(yes, a.compute(yes, Op::ADD, i64, {call, a.constant(yes, 1)}));
    a.ret(no, a.constant(no, 0));
    auto& apply = nonTail.functions.emplace_back("apply", i64);
    Id target = apply.parameter(0, pointer), arg = apply.parameter(0, i64);
    apply.ret(0, apply.emit(0, {Kind::callIndirect, i64, 0, {target, arg}}));
    auto reports = optimize(nonTail, 2);
    CHECK(ran(reports, "direct") && !ran(reports, "tail") && count(nonTail.functions[0]) == 1);
    CHECK(run(lower(nonTail), 17) == 17);

    Module infinite;
    auto& g = infinite.functions.emplace_back("no exit", u64);
    g.ret(0, g.emit(0, {Kind::call, u64, 0}));
    CHECK(!ran(optimize(infinite, 2), "tail") && count(g) == 1);
    CHECK(vm::Machine(lower(infinite), {.words = vm::globalBase + 31}).execute().fault == vm::Fault::stack);
}

void wrapperLimits() {
    // Keep many values live until the reduction. Inlining into a caller
    // with another large call would increase that call's frame offset.
    auto setup = [](unsigned terms, bool sibling = false) {
        Module m;
        auto& entry = m.functions.emplace_back("wrapper", i64);
        Id x = entry.parameter(0, i64);
        Id value = entry.emit(0, {Kind::call, i64, 1, {x}});
        if (sibling) value = entry.emit(0, {Kind::call, i64, 2, {value}});
        entry.ret(0, value);
        auto& g = m.functions.emplace_back("many live values", i64);
        Id a = g.parameter(0, i64);
        std::vector<Id> inputs;
        for (unsigned i = 1; i <= terms; ++i)
            inputs.push_back(g.compute(0, Op::ADD, i64, {a, g.constant(0, i)}));
        Id result = inputs.front();
        for (unsigned i = 1; i < terms; ++i)
            result = g.compute(0, Op::XOR, i64, {result, inputs[i]});
        g.ret(0, result);
        if (sibling) {
            auto& h = m.functions.emplace_back("needs stack space", i64);
            h.locals = 48;
            h.ret(0, h.parameter(0, i64));
        }
        return m;
    };

    auto m = setup(16); // exactly 48 IR instructions including return
    auto original = lower(m);
    checkInline(m);
    CHECK(!count(m.functions[0]));
    auto expanded = lower(m);
    for (Word x : {Word(0), Word(11), ~Word(0)})
        CHECK(run(original, x) == run(expanded, x));

    auto over = setup(17);
    checkInline(over, false);
    auto local = setup(15);
    local.functions[1].locals = 1;
    checkInline(local, false);
    auto shared = setup(15);
    auto& take = shared.functions.emplace_back("callback", pointer);
    take.ret(0, take.emit(0, {Kind::function, pointer, 1}));
    checkInline(shared, false);

    auto pressure = setup(15, true);
    checkInline(pressure, false);
    auto program = lower(pressure);
    vm::Machine tight(program, {.words = vm::globalBase + 59});
    tight.entryFrame()[1] = 33;
    CHECK(tight.execute() && tight.entryFrame()[0] == run(program, 33));
}

void mediumChain() {
    // Each helper below is larger than a short wrapper. Only the root can
    // consume the extra allowance, even with a single use at every step.
    Module m;
    auto& caller = m.functions.emplace_back("root", i64);
    caller.ret(0, caller.emit(0, {Kind::call, i64, 1, {caller.parameter(0, i64)}}));
    constexpr Id length = 128;
    for (Id level = 1; level <= length; ++level) {
        auto& f = m.functions.emplace_back("helper", i64);
        Id x = f.parameter(0, i64);
        for (Id i = 0; i < 17; ++i)
            x = f.compute(0, i % 2 ? Op::XOR : Op::ADD, i64, {x, f.constant(0, level + i)});
        if (level != length) x = f.emit(0, {Kind::call, i64, level + 1, {x}});
        f.ret(0, x);
    }
    auto program = lower(m);
    checkInline(m);
    CHECK(count(m.functions[0]) == 1);
    CHECK(size(m.functions[0]) > 32);
    for (Id i = 1; i < length; ++i)
        CHECK(count(m.functions[i]) == 1 && size(m.functions[i]) == 36);
    CHECK(run(program, 38) == run(lower(m), 38));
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
    literalPath();
    constructAfterFolding();
    smallAfterFolding();
    indirect();
    targetMerge();
    keepIndirect();
    storedCallbacks();
    selectCallback();
    callbackGrowth();
    objects();
    recursion();
    tailArguments();
    forwardedTail();
    voidTail();
    rejectTail();
    wrapperLimits();
    mediumChain();
    growthLimit();
    std::cout << "IR inlining checks passed\n";
}
