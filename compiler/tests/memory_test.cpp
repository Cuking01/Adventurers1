#include "advcc/optimize.hpp"
#include "sys_probe.hpp"

#include <algorithm>
#include <array>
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
Id global(Function& f, Index address) {
    return f.emit(0, {Kind::global, Type::pointer, address});
}
Id local(Function& f, Index offset) {
    return f.emit(0, {Kind::local, Type::pointer, offset});
}
Id load(Function& f, Id pointer, Type type = Type::u64) {
    return f.emit(0, {Kind::load, type, 0, {pointer}});
}
void store(Function& f, Id pointer, Id value) {
    f.emit(0, {Kind::store, Type::unit, 0, {pointer, value}});
}
vm::Program optimized(Module& m, bool expected = true) {
    verify(m);
    CHECK(simplifyMemory(m.functions[0]) == expected);
    verify(m);
    return lower(m);
}

void forward() {
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("same_cell", Type::u64);
    f.locals = 2;
    Id x = f.parameter(0, Type::u64), y = f.parameter(0, Type::u64);
    // The two address spaces share numeric index 1. Duplicate global
    // address nodes must alias one another but never local slot 1.
    Id p = global(f, 1), q = local(f, 1);
    store(f, p, x);
    Id first = load(f, global(f, 1));
    store(f, q, first);
    store(f, global(f, 1), y);
    Id current = load(f, p);
    store(f, p, current);
    Id saved = load(f, local(f, 1));
    Id join = f.addBlock();
    f.branch(0, current, {join, {first}}, {join, {current}});
    Id selected = f.parameter(join, Type::u64);
    f.ret(join, f.compute(join, Op::ADD, Type::u64, {saved, selected}));
    const auto oldSize = f.blocks[0].code.size();
    auto before = lower(m), after = optimized(m);
    CHECK(oldSize == f.blocks[0].code.size() + 5); // three loads and two stores
    CHECK(after.code.size() < before.code.size()); // edge copies can change too
    CHECK(!simplifyMemory(f));
    CHECK(f.blocks[0].end.value == y);
    CHECK(f.blocks[0].end.yes.arguments[0] == x && f.blocks[0].end.no.arguments[0] == y);
    for (auto* program : {&before, &after}) {
        vm::Machine machine(*program);
        for (Word v : {0, 31}) {
            machine.entryFrame()[1] = 17;
            machine.entryFrame()[2] = v;
            CHECK(machine.execute());
            CHECK(machine.entryFrame()[0] == (v ? 34 : 17));
            CHECK(machine.memory()[adventure::vm::globalBase] == v && machine.entryFrame()[4] == 17);
        }
    }
}

void mixedTypes() {
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("raw", Type::u64);
    Id p = global(f, 1);
    Id x = f.parameter(0, Type::f64);
    store(f, p, x);
    Id bits = load(f, p);
    Id copy = load(f, p);
    store(f, p, f.constant(0, 9));
    f.ret(0, copy);
    auto before = lower(m), after = optimized(m);
    CHECK(f.blocks[0].end.value == bits && after.code.size() < before.code.size());
    CHECK(f.nodes[bits].op == Op::MOV && f.nodes[bits].inputs == std::vector<Id>{x});
    CHECK(!simplifyMemory(f));
    for (auto* program : {&before, &after}) {
        vm::Machine machine(*program);
        for (Word value : {0x8000000000000000ull, 0x7ff800000000abcdull, 0x7ff0000000000001ull}) {
            machine.entryFrame()[1] = value;
            CHECK(machine.execute() && machine.entryFrame()[0] == value);
            CHECK(machine.memory()[adventure::vm::globalBase] == 9);
        }
    }
}

void rawPointerCopy() {
    Module m;
    m.globals = {0, 0};
    auto& f = m.functions.emplace_back("pointer via word", Type::u64);
    f.locals = 1;
    Id x = f.parameter(0, Type::u64), cell = local(f, 0);
    Id first = global(f, 1), second = global(f, 2);
    store(f, first, cell);
    store(f, second, load(f, first));
    Id restored = load(f, second, Type::pointer);
    store(f, restored, x);
    f.ret(0, load(f, cell));
    auto before = lower(m), after = optimized(m);
    // The pointer remains symbolic until lowering, so we can also prove
    // that the write through it defines the following direct load.
    CHECK(f.blocks[0].end.value == x);
    for (auto* program : {&before, &after}) {
        vm::Machine machine(*program);
        machine.entryFrame()[1] = 42;
        CHECK(machine.execute() && machine.entryFrame()[0] == 42);
        CHECK(machine.memory()[vm::globalBase] == machine.memory()[vm::globalBase + 1]);
    }
}

void rawIndirect() {
    Module m;
    m.globals = {17};
    auto& f = m.functions.emplace_back("checked pointer", Type::u64);
    Id p = f.parameter(0, Type::pointer), x = f.parameter(0, Type::f64);
    store(f, p, x);
    f.ret(0, load(f, p));
    auto before = lower(m), after = optimized(m);
    CHECK(f.nodes[f.blocks[0].end.value].op == Op::MOV);
    for (auto* program : {&before, &after}) {
        vm::Machine machine(*program);
        constexpr Word snan = 0x7ff0000000000001ULL;
        machine.entryFrame()[1] = vm::globalBase;
        machine.entryFrame()[2] = snan;
        CHECK(machine.execute() && machine.entryFrame()[0] == snan);
        CHECK(machine.memory()[vm::globalBase] == snan);
        machine.entryFrame()[1] = 0;
        CHECK(machine.execute().fault == vm::Fault::address);
    }
}

void barriers() {
    using enum Op;
    for (Op op : {SDIV, UDIV, SREM, UREM, F2I, F2U}) {
        Module m;
        m.globals = {0};
        auto& f = m.functions.emplace_back("fault");
        Id p = global(f, 1);
        store(f, p, f.constant(0, 42));
        const bool conversion = op == F2I || op == F2U;
        if (conversion)
            f.compute(0, op, Type::u64, {f.constant(0, 0x7ff0000000000000ull, Type::f64)});
        else
            f.compute(0, op, Type::u64, {f.constant(0, 1), f.constant(0, 0)});
        store(f, p, f.constant(0, 99));
        f.ret(0);
        vm::Machine machine(optimized(m, false));
        CHECK(machine.execute().fault == (conversion ? vm::Fault::conversion : vm::Fault::divideByZero));
        CHECK(machine.memory()[adventure::vm::globalBase] == 42);
    }

    // The writes in opposite branches cannot cancel one another. Neither
    // branch can forward its value into the common successor.
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("diamond", Type::u64);
    Id p = global(f, 1), cond = f.parameter(0, Type::u64);
    Id a = f.addBlock(), b = f.addBlock(), join = f.addBlock();
    f.branch(0, cond, {a}, {b});
    for (Id side : {a, b}) {
        f.emit(side, {Kind::store, Type::unit, 0, {p, f.constant(side, side)}});
        f.jump(side, join);
    }
    f.ret(join, f.emit(join, {Kind::load, Type::u64, 0, {p}}));
    vm::Machine machine(optimized(m, false));
    for (Word v : {0, 1}) {
        machine.entryFrame()[1] = v;
        CHECK(machine.execute() && machine.entryFrame()[0] == (v ? a : b));
    }
}

void unknownAddresses() {
    for (bool write : {false, true}) {
        Module m;
        m.globals = {0};
        auto& f = m.functions.emplace_back("unknown", Type::u64);
        Id p = f.parameter(0, Type::pointer), g = global(f, 1);
        store(f, g, f.constant(0, 42, Type::u64));
        if (write) store(f, p, f.constant(0, 83, Type::u64));
        Id observed = load(f, write ? g : p);
        store(f, g, f.constant(0, 17, Type::u64));
        f.ret(0, observed);
        vm::Machine machine(optimized(m, false));
        machine.entryFrame()[1] = vm::globalBase; // aliases the direct global
        CHECK(machine.execute() && machine.entryFrame()[0] == (write ? 83 : 42));
        CHECK(machine.memory()[adventure::vm::globalBase] == 17);
        machine.entryFrame()[1] = 0; // trap before the final store
        CHECK(machine.execute().fault == vm::Fault::address &&
              machine.memory()[adventure::vm::globalBase] == 42);
    }
}

void joins() {
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("join", Type::u64);
    f.locals = 3;
    Id x = f.parameter(0, Type::u64), y = f.parameter(0, Type::u64);
    Id base = local(f, 2), other = local(f, 1), state = global(f, 1);
    Id offset = f.compute(0, Op::ADD, Type::pointer, {f.constant(0, ~Word(0)), base});
    Id copy = f.compute(0, Op::MOV, Type::pointer, {offset});
    Id a = f.addBlock(), b = f.addBlock(), join = f.addBlock();
    store(f, state, x);
    f.branch(0, x, {a}, {b});
    for (Id side : {a, b}) {
        // The same frame cell and SSA value on both paths, but two
        // different address expressions. It does not alias global 1.
        f.emit(side, {Kind::store, Type::unit, 0, {side == a ? copy : other, y}});
        f.jump(side, join);
    }
    Id v = f.emit(join, {Kind::load, Type::u64, 0, {other}});
    Id w = f.emit(join, {Kind::load, Type::u64, 0, {state}});
    Id result = f.compute(join, Op::SUB, Type::u64, {v, w});
    f.ret(join, result);
    auto program = optimized(m);
    CHECK(f.nodes[result].inputs == (std::vector<Id>{y, x}));
    CHECK(!simplifyMemory(f));
    vm::Machine machine(program);
    for (Word n : {0, 3}) {
        machine.entryFrame()[1] = n;
        machine.entryFrame()[2] = 42;
        CHECK(machine.execute() && machine.entryFrame()[0] == 42 - n);
        CHECK(machine.memory()[adventure::vm::globalBase] == n && machine.entryFrame()[4] == 42);
    }

    Module sideExit;
    sideExit.globals = {0};
    auto& g = sideExit.functions.emplace_back("observe prior store");
    Id p = global(g, 1), cond = g.parameter(0, Type::u64);
    Id rewrite = g.addBlock(), finish = g.addBlock();
    store(g, p, g.constant(0, 3));
    g.branch(0, cond, {rewrite}, {finish});
    g.emit(rewrite, {Kind::store, Type::unit, 0, {p, g.constant(rewrite, 7)}});
    g.jump(rewrite, finish);
    g.ret(finish);
    vm::Machine observer(optimized(sideExit, false));
    for (Word n : {1, 0}) {
        observer.entryFrame()[0] = n;
        CHECK(observer.execute() && observer.memory()[adventure::vm::globalBase] == (n ? 7 : 3));
    }
}

void overwritePointer() {
    enum class Between { nothing, sameValue, forwarded, direct, indirect, divide };
    for (auto kind : {Between::nothing, Between::sameValue, Between::forwarded, Between::direct,
                      Between::indirect, Between::divide}) {
        Module m;
        m.globals = {3};
        auto& f = m.functions.emplace_back("checked overwrite", Type::u64);
        Id p = f.parameter(0, Type::pointer), q = f.parameter(0, Type::pointer);
        Id first = f.constant(0, 11, Type::u64);
        store(f, p, first);
        Id result = first;
        if (kind == Between::forwarded) result = load(f, p);
        if (kind == Between::direct) result = load(f, global(f, 1));
        if (kind == Between::indirect) result = load(f, q);
        if (kind == Between::divide)
            result = f.compute(0, Op::UDIV, Type::u64, {first, f.constant(0, 0, Type::u64)});
        store(f, p, kind == Between::sameValue ? first : f.constant(0, 22, Type::u64));
        f.ret(0, result);
        const bool coalesce =
            kind == Between::nothing || kind == Between::sameValue || kind == Between::forwarded;
        auto program = optimized(m, coalesce);
        CHECK(std::count_if(f.blocks[0].code.begin(), f.blocks[0].code.end(), [&](Id id) {
            return f.nodes[id].kind == Kind::store;
        }) == (coalesce ? 1 : 2));
        for (Word target : {0u, vm::globalBase}) {
            for (Word other : {0u, vm::globalBase}) {
                vm::Machine machine(program);
                auto frame = machine.entryFrame();
                frame[1] = target;
                frame[2] = other;
                auto r = machine.execute();
                Word stored = machine.memory()[vm::globalBase];
                if (!target)
                    CHECK(r.fault == vm::Fault::address && stored == 3);
                else if (kind == Between::divide)
                    CHECK(r.fault == vm::Fault::divideByZero && stored == 11);
                else if (kind == Between::indirect && !other)
                    CHECK(r.fault == vm::Fault::address && stored == 11);
                else
                    CHECK(r && frame[0] == 11 && stored == (kind == Between::sameValue ? 11u : 22u));
            }
        }
    }
}

void indirect() {
    for (bool clobber : {false, true}) {
        Module m;
        m.globals = {3, 7};
        auto& f = m.functions.emplace_back("checked pointer", Type::u64);
        Id p = f.parameter(0, Type::pointer), x = f.parameter(0, Type::u64);
        Id divisor = f.parameter(0, Type::u64), g = global(f, 1);
        store(f, p, x);
        // A possible fault makes the previous write observable. On normal
        // continuation the loaded value still agrees with that write.
        f.compute(0, Op::UDIV, Type::u64, {x, divisor});
        Id change = f.addBlock(), join = f.addBlock();
        f.branch(0, x, {change}, {join});
        if (clobber) f.emit(change, {Kind::store, Type::unit, 0, {g, f.constant(change, 19)}});
        f.jump(change, join);
        f.ret(join, f.emit(join, {Kind::load, Type::u64, 0, {p}}));
        auto program = optimized(m, !clobber);
        if (!clobber) CHECK(f.blocks[join].end.value == x);
        for (Word target : {0u, vm::globalBase}) {
            vm::Machine bad(program);
            bad.entryFrame()[1] = target;
            bad.entryFrame()[2] = 29;
            CHECK(bad.execute().fault == (target ? vm::Fault::divideByZero : vm::Fault::address));
            CHECK(bad.memory()[vm::globalBase] == (target ? 29u : 3u));
        }
        vm::Machine machine(program);
        auto frame = machine.entryFrame();
        frame[1] = vm::globalBase;
        frame[2] = 29;
        frame[3] = 2;
        CHECK(machine.execute() && frame[0] == (clobber ? 19 : 29));
        frame[1] = vm::globalBase + 1;
        CHECK(machine.execute() && frame[0] == 29 && machine.memory()[adventure::vm::globalBase + 1] == 29);
    }
    Module invalid;
    auto& f = invalid.functions.emplace_back("large offset", Type::u64);
    f.locals = 2;
    Id cell = local(f, 1);
    store(f, cell, f.constant(0, 7, Type::u64));
    Id huge = f.compute(0, Op::ADD, Type::pointer, {cell, f.constant(0, Word(1) << 32)});
    f.ret(0, load(f, huge));
    CHECK(vm::Machine(optimized(invalid, false)).execute().fault == vm::Fault::address);
}

void loopHeader() {
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("loop", Type::u64);
    Id start = f.parameter(0, Type::u64), p = global(f, 1);
    Id header = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    store(f, p, start);
    f.jump(0, header);
    Id n = f.emit(header, {Kind::load, Type::u64, 0, {p}});
    f.branch(header, n, {body}, {done});
    Id next = f.compute(body, Op::SUB, Type::u64, {n, f.constant(body, 1)});
    f.emit(body, {Kind::store, Type::unit, 0, {p, next}});
    f.jump(body, header);
    f.ret(done, n);
    vm::Machine machine(optimized(m, false));
    machine.entryFrame()[1] = 71;
    CHECK(machine.execute() && !machine.entryFrame()[0] && !machine.memory()[adventure::vm::globalBase]);
}

enum class Fill {
    field,
    signedIndex,
    boundary,
    observed,
    preFault,
    bodyFault,
    read,
    empty,
    dynamic,
    other,
    longRange,
    stride,
    badIndex,
    earlyExit,
    global,
    overlap,
    otherStore,
    wideOffset
};

Module fill(Fill mode) {
    Module m;
    auto& f = m.functions.emplace_back("fill", Type::u64);
    f.locals = 6;
    Id input = f.parameter(0, Type::u64), check = f.parameter(0, Type::u64);
    Id h = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    const bool signedIndex = mode == Fill::signedIndex;
    const auto type = signedIndex ? Type::i64 : Type::u64;
    auto literal = [&](Word n) { return f.constant(0, n, type); };
    Id slot = local(f, 0);
    Id one = literal(1), two = literal(2);
    Id base = f.compute(0, Op::ADD, Type::pointer, {slot, one});
    if (mode == Fill::wideOffset)
        base = f.compute(0, Op::ADD, Type::pointer, {slot, literal(0x100000001ull)});
    if (mode == Fill::global) {
        m.globals.resize(6);
        base = global(f, 1);
    }
    for (Index j = 0; j < f.locals; ++j) {
        store(f, local(f, j), literal(40 + j));
        if (j == 2 && mode == Fill::boundary) f.compute(0, Op::UDIV, Type::u64, {input, check});
    }
    auto result = f.compute(0, Op::ADD, Type::pointer, {slot, check});
    if (mode == Fill::observed) load(f, result);
    if (mode == Fill::preFault) f.compute(0, Op::UDIV, Type::u64, {input, check});
    Id limit = mode == Fill::dynamic ? input : literal(mode == Fill::longRange ? 6 : 4);
    Id i = f.parameter(h, type);
    f.jump(0, h, {mode == Fill::empty ? limit : one});
    Id test =
        f.compute(h, signedIndex ? Op::SLT : Op::ULT, Type::mask, {mode == Fill::other ? input : i, limit});
    if (signedIndex) test = f.compute(h, Op::NEG, type, {test});
    f.branch(h, test, {body}, {done});
    Id index = signedIndex ? f.compute(body, Op::MOV, Type::u64, {i}) : i;
    if (mode == Fill::badIndex) index = f.compute(body, Op::SUB, type, {i, one});
    Id dest = f.compute(body, Op::ADD, Type::pointer, {index, base});
    Id value = f.compute(body, Op::ADD, Type::u64, {input, index});
    if (mode == Fill::read) value = f.emit(body, {Kind::load, Type::u64, 0, {dest}});
    if (mode == Fill::bodyFault) {
        Id divisor = f.compute(body, Op::SUB, type, {i, two});
        value = f.compute(body, Op::UDIV, Type::u64, {input, divisor});
    }
    f.emit(body, {Kind::store, Type::unit, 0, {dest, value}});
    if (mode == Fill::overlap || mode == Fill::otherStore) {
        Id second = f.compute(body, Op::ADD, Type::pointer, {slot, mode == Fill::overlap ? i : check});
        f.emit(body, {Kind::store, Type::unit, 0, {second, input}});
    }
    Id next = f.compute(body, Op::ADD, type, {mode == Fill::stride ? two : one, i});
    if (mode == Fill::earlyExit)
        f.branch(body, input, {h, {next}}, {done});
    else
        f.jump(body, h, {next});
    f.ret(done, f.emit(done, {Kind::load, Type::u64, 0, {result}}));
    verify(m);
    return m;
}

void overwritten() {
    for (auto mode : {Fill::field, Fill::signedIndex, Fill::boundary, Fill::overlap}) {
        auto m = fill(mode);
        auto plain = lower(m, false);
        CHECK(simplifyFills(m.functions[0]));
        verify(m);
        auto optimizedProgram = lower(m);
        auto& f = m.functions[0];
        auto stores =
            std::ranges::count_if(f.blocks[0].code, [&](Id id) { return f.nodes[id].kind == Kind::store; });
        // Only offsets [2, 5) are overwritten. A potentially failing
        // preheader division after offset 2 keeps the first of these.
        auto expected = mode == Fill::boundary ? 4 : 3;
        if (mode == Fill::overlap) --expected; // The second column also fills offset 1.
        CHECK(stores == expected);
        for (Index i = 0; i < f.locals; ++i) {
            for (auto* program : {&plain, &optimizedProgram}) {
                vm::Machine instance(*program);
                auto* p = &instance;
                p->entryFrame()[1] = 103;
                p->entryFrame()[2] = i;
                auto result = p->execute();
                if (mode == Fill::boundary && i == 0) {
                    CHECK(result.fault == vm::Fault::divideByZero);
                    CHECK(p->entryFrame()[3 + 2] == 42);
                } else {
                    auto value = i >= 2 && i < 5 ? 102 + i : 40 + i;
                    if (mode == Fill::overlap && i >= 1 && i < 4) value = 103;
                    CHECK(result && p->entryFrame()[0] == value);
                }
            }
        }
    }
    for (auto mode : {Fill::observed, Fill::preFault, Fill::bodyFault, Fill::read, Fill::empty, Fill::dynamic,
                      Fill::other, Fill::longRange, Fill::stride, Fill::badIndex, Fill::earlyExit,
                      Fill::global, Fill::otherStore, Fill::wideOffset}) {
        auto m = fill(mode);
        auto initial = dump(m);
        CHECK(!simplifyFills(m.functions[0]));
        vm::Machine after(lower(m));
        CHECK(dump(m) == initial);
        if (mode == Fill::preFault || mode == Fill::bodyFault) {
            after.entryFrame()[1] = 103;
            after.entryFrame()[2] = 0;
            CHECK(after.execute().fault == vm::Fault::divideByZero);
            CHECK(after.entryFrame()[3 + 4] == 44);
        }
    }
}

void knownCallback() {
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("install", Type::u64);
    Id x = f.parameter(0, Type::u64);
    Id p = global(f, 1), fn = f.emit(0, {Kind::function, Type::pointer, 1});
    store(f, p, fn);
    Id skip = f.addBlock(), invoke = f.addBlock();
    f.branch(0, x, {invoke}, {skip});
    f.ret(skip, x);
    Id selected = f.emit(invoke, {Kind::load, Type::pointer, 0, {p}});
    f.ret(invoke, f.emit(invoke, {Kind::callIndirect, Type::u64, 0, {selected, x}}));
    auto& g = m.functions.emplace_back("double", Type::u64);
    Id n = g.parameter(0, Type::u64);
    g.ret(0, g.compute(0, Op::ADD, Type::u64, {n, n}));
    auto original = lower(m);
    optimize(m, 2);
    auto program = lower(m);
    CHECK(std::ranges::count(program.code, Op::CALLR, &vm::Instruction::op) == 0);
    CHECK(std::ranges::count(program.code, Op::CALL, &vm::Instruction::op) == 0);
    CHECK(program.code.size() < original.code.size());
    vm::Machine machine(program);
    for (Word value : {0, 21}) {
        machine.entryFrame()[1] = value;
        CHECK(machine.execute() && machine.entryFrame()[0] == value * 2 &&
              machine.memory()[adventure::vm::globalBase] == 2);
    }
}

void keepFoldedStore() {
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("update and return", Type::u64);
    Id x = f.parameter(0, Type::u64), g = global(f, 1);
    Id next = f.compute(0, Op::ADD, Type::u64, {x, f.constant(0, 1)});
    store(f, g, next);
    f.ret(0, load(f, g));
    // Reusing next as the return value would force an extra temporary.
    // Keep ADD writing directly to the global, then MOV and RET.
    auto program = optimized(m, false);
    CHECK(program.code.size() == 3 && program.code.front().op == Op::ADD);
    CHECK(program.code.front().mode(0) == vm::Mode::absolute);
    vm::Machine machine(program);
    machine.entryFrame()[1] = 18;
    CHECK(machine.execute() && machine.entryFrame()[0] == 19 &&
          machine.memory()[adventure::vm::globalBase] == 19);
}

Module generate(std::mt19937_64& rng) {
    Module m;
    m.globals = {rng(), rng(), rng()};
    auto& f = m.functions.emplace_back("random", Type::u64);
    f.locals = 2;
    Id x = f.parameter(0, Type::u64), y = f.parameter(0, Type::u64), p = f.parameter(0, Type::pointer);
    auto randomAddress = [&] {
        Index cell = Index(rng() % 6);
        if (cell < 3) return global(f, cell + 1);
        if (cell < 5) return local(f, cell - 3);
        return p;
    };
    store(f, local(f, 0), x);
    store(f, local(f, 1), y);
    store(f, global(f, 1), x);
    Id acc = load(f, global(f, 1)); // always a forwarding opportunity
    store(f, global(f, 1), y);
    Id callback = f.emit(0, {Kind::function, Type::pointer, 1});
    for (int i = 0; i < 48; ++i) {
        Id q = randomAddress();
        switch (rng() % 8) {
        case 0:
            acc = f.compute(0, Op::XOR, Type::u64, {load(f, q), acc});
            break;
        case 1:
            store(f, q, acc);
            break;
        case 2:
            store(f, q, y);
            store(f, q, acc);
            break;
        case 3:
            store(f, q, load(f, q));
            break;
        case 4:
            store(f, q, acc);
            acc = f.compute(0, Op::ADD, Type::u64, {load(f, q), x});
            break;
        case 5:
            store(f, q, x);
            acc = probes::emit(f, 0, Type::u64, 0, {acc});
            store(f, q, y);
            break;
        default: {
            Id target = global(f, 1);
            store(f, target, acc);
            Id v = (rng() & 1) ? f.emit(0, {Kind::call, Type::u64, 1, {x}})
                               : f.emit(0, {Kind::callIndirect, Type::u64, 0, {callback, y}});
            acc = f.compute(0, Op::ADD, Type::u64, {v, load(f, target)});
            break;
        }
        }
    }
    f.ret(0, acc);
    auto& helper = m.functions.emplace_back("mutate", Type::u64);
    Id arg = helper.parameter(0, Type::u64), g = global(helper, 1);
    Id old = load(helper, g);
    store(helper, g, helper.compute(0, Op::SUB, Type::u64, {arg, old}));
    helper.ret(0, old);
    return m;
}

// Split a straight-line fixture into diamonds. The two sides may overwrite
// the same cell, call an observer, fault, or leave all incoming values intact.
void addBranches(Function& f, std::mt19937_64& rng) {
    auto code = std::move(f.blocks[0].code);
    f.blocks[0].code.clear();
    Id ret = f.blocks[0].end.value;
    f.blocks[0].end = {};
    Id x = f.blocks[0].parameters[0], y = f.blocks[0].parameters[1], p = f.blocks[0].parameters[2];
    Id current = 0;
    for (std::size_t i = 0; i < code.size(); ++i) {
        // Keep the prefix's unconditional forwarding opportunity.
        if (i >= 12 && rng() % 11 == 0) {
            Id mask = f.constant(current, Word(1) << (rng() % 64), Type::u64);
            Id cond = f.compute(current, Op::AND, Type::u64, {x, mask});
            Id a = f.addBlock(), b = f.addBlock(), join = f.addBlock();
            f.branch(current, cond, {a}, {b});
            for (Id side : {a, b}) {
                Id v = (rng() & 1) ? x : y;
                switch (rng() % 10) {
                case 0:
                case 1: {
                    Id g = f.emit(side, {Kind::global, Type::pointer, 1});
                    f.emit(side, {Kind::store, Type::unit, 0, {g, v}});
                    break;
                }
                case 2:
                    f.emit(side, {Kind::store, Type::unit, 0, {p, v}});
                    break;
                case 3:
                    probes::emit(f, side, Type::u64, 0, {v});
                    break;
                case 4:
                    f.emit(side, {Kind::call, Type::u64, 1, {v}});
                    break;
                case 5:
                    f.compute(side, Op::UDIV, Type::u64, {v, f.constant(side, rng() & 1)});
                    break;
                default:
                    break;
                }
                f.jump(side, join);
            }
            current = join;
        }
        f.blocks[current].code.push_back(code[i]);
    }
    f.ret(current, ret);
}

struct Observer {
    using Snapshot = std::array<Word, 5>;
    vm::Machine* machine = nullptr;
    bool reject = false;
    std::vector<std::pair<Snapshot, Word>> calls;

    // Compare the three globals and two explicitly addressable locals.
    // Temporary SSA slots are compiler-private and can move between builds.
    Snapshot snapshot() const {
        auto mem = machine->memory();
        auto frame = machine->entryFrame();
        return {mem[adventure::vm::globalBase], mem[adventure::vm::globalBase + 1],
                mem[adventure::vm::globalBase + 2], frame[4], frame[5]};
    }

    vm::SystemCall binding() {
        return probes::handler(1, 5, [this](auto input, auto output) {
            auto values = snapshot();
            calls.emplace_back(values, input[0]);
            output[0] = input[0] ^ values[0] ^ values[4];
            return !reject;
        });
    }
};

void differential() {
    std::mt19937_64 rng(5427);
    for (int i = 0; i < 256; ++i) {
        Module m = generate(rng);
        if (i % 2) addBranches(m.functions[0], rng);
        // Lower the same IR without VM operand folding too. Comparing
        // only the two optimized backends could hide a shared mistake.
        auto direct = lower(m, false), folded = lower(m), optimizedProgram = optimized(m);
        constexpr auto g = vm::globalBase;
        constexpr std::array<Word, 8> addresses{g, g + 1, g + 2, g + 7, g + 8, 0, vm::Options{}.words, g};
        for (std::size_t j = 0; j < addresses.size(); ++j) {
            Observer reference, a, b;
            vm::Machine raw(direct, {}, {reference.binding()});
            vm::Machine before(folded, {}, {a.binding()}), after(optimizedProgram, {}, {b.binding()});
            reference.machine = &raw;
            a.machine = &before;
            b.machine = &after;
            raw.entryFrame()[1] = before.entryFrame()[1] = after.entryFrame()[1] = rng();
            raw.entryFrame()[2] = before.entryFrame()[2] = after.entryFrame()[2] = rng();
            raw.entryFrame()[3] = before.entryFrame()[3] = after.entryFrame()[3] = addresses[j];
            reference.reject = a.reject = b.reject = (j + 1 == addresses.size());
            reference.calls.clear();
            a.calls.clear();
            b.calls.clear();
            auto original = raw.execute(), left = before.execute(), right = after.execute();
            CHECK(original.fault == left.fault && original.trapCode == left.trapCode);
            if (original) CHECK(raw.entryFrame()[0] == before.entryFrame()[0]);
            CHECK(reference.calls == a.calls && reference.snapshot() == a.snapshot());
            CHECK(left.fault == right.fault && left.trapCode == right.trapCode);
            if (left) CHECK(before.entryFrame()[0] == after.entryFrame()[0]);
            CHECK(a.calls == b.calls && a.snapshot() == b.snapshot());
        }
    }
}
} // namespace

int main() {
    forward();
    mixedTypes();
    rawPointerCopy();
    rawIndirect();
    barriers();
    unknownAddresses();
    joins();
    overwritePointer();
    indirect();
    loopHeader();
    overwritten();
    knownCallback();
    keepFoldedStore();
    differential();
    std::cout << "Memory optimization checks passed\n";
}
