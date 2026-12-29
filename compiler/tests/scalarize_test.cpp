#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "sys_probe.hpp"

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
Id local(Function& f, Index cell, Id b = 0) {
    return f.emit(b, {Kind::local, Type::pointer, cell});
}
Id offset(Function& f, Id p, Word i) {
    return f.compute(0, Op::ADD, Type::pointer, {p, f.constant(0, i, Type::u64)});
}
void store(Function& f, Id p, Id value, Id b = 0) {
    f.emit(b, {Kind::store, Type::unit, 0, {p, value}});
}
Id load(Function& f, Id p, Type type = Type::i64, Id b = 0) {
    return f.emit(b, {Kind::load, type, 0, {p}});
}
Word execute(vm::Machine& machine, std::initializer_list<Word> args) {
    CHECK(machine.entryFrame().size() >= args.size() + 1);
    std::copy(args.begin(), args.end(), machine.entryFrame().begin() + 1);
    CHECK(machine.execute());
    return machine.entryFrame()[0];
}

void nestedFields() {
    // Two records of two cells each, followed by a previously marked scalar.
    Module m;
    m.globals = {100};
    auto& f = m.functions.emplace_back("records", Type::i64);
    f.locals = 5;
    f.scalars = {4};
    Id x = f.parameter(0, Type::i64), cond = f.parameter(0, Type::mask);
    Id output = f.emit(0, {Kind::global, Type::pointer, 1});
    Id a = local(f, 0), b = offset(f, a, 1);
    Id stride = f.compute(0, Op::MUL, Type::i64, {f.constant(0, 1), f.constant(0, 2)});
    Id c = f.compute(0, Op::ADD, Type::pointer, {a, stride}), d = offset(f, c, 1);
    Id saved = local(f, 4);
    store(f, a, x);
    store(f, b, f.constant(0, 5));
    store(f, c, f.constant(0, 6));
    store(f, d, f.constant(0, 7));
    store(f, saved, load(f, output));
    auto yes = f.addBlock(), no = f.addBlock(), join = f.addBlock();
    f.branch(0, cond, {yes}, {no});
    // The same cells are reached via unrelated address expressions.
    auto prev = f.compute(yes, Op::ADD, Type::pointer, {f.constant(yes, ~Word(0)), c});
    store(f, prev, x, yes);
    f.jump(yes, join);
    auto back = f.compute(no, Op::SUB, Type::pointer, {d, f.constant(no, 1)});
    store(f, back, x, no);
    f.jump(no, join);
    Id sum = load(f, a, Type::i64, join);
    for (Id p : {b, local(f, 2, join), d, saved})
        sum = f.compute(join, Op::ADD, Type::i64, {sum, load(f, p, Type::i64, join)});
    store(f, output, sum, join);
    f.ret(join, sum);
    // Unreachable escapes have no effect on the proof.
    Id dead = f.addBlock();
    f.ret(dead, a);

    const auto original = lower(m);
    std::vector<PassReport> reports;
    simplify(m, reports); // folds the stride
    verify(m);
    CHECK(scalarize(f));
    verify(m);
    CHECK(!scalarize(f));
    CHECK(f.locals == 5 && f.scalars == (std::vector<Index>{0, 1, 2, 3, 4}));
    CHECK(f.nodes[prev].kind == Kind::local && f.nodes[prev].data == 1);
    CHECK(f.nodes[back].kind == Kind::local && f.nodes[back].data == 2);
    CHECK(promote(f) == 5);
    verify(m);
    CHECK(f.locals == 0 && f.scalars.empty());
    CHECK(f.blocks[join].parameters.size() == 2);
    simplify(m, reports);
    const auto optimized = lower(m);
    CHECK(optimized.code.size() < original.code.size());
    CHECK(optimized.functions.front().slots < original.functions.front().slots);
    vm::Machine before(original), after(optimized);
    Word last = 100;
    for (Word flag : {Word(0), ~Word(0)}) {
        for (Word arg : {Word(41), Word(0), ~Word(0), Word(1) << 63}) {
            last += 2 * arg + (flag ? 6 : 5) + 7;
            CHECK(execute(before, {arg, flag}) == last);
            CHECK(execute(after, {arg, flag}) == last);
            CHECK(before.memory()[adventure::vm::globalBase] == last &&
                  after.memory()[adventure::vm::globalBase] == last);
        }
    }
}

void selectedAddresses() {
    for (bool writing : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("selected local", Type::i64);
        f.locals = 2;
        auto cond = f.parameter(0, Type::i64), x = f.parameter(0, Type::i64);
        auto a = local(f, 0), b = local(f, 1);
        store(f, a, f.constant(0, 5));
        store(f, b, f.constant(0, 7));
        auto join = f.addBlock();
        f.branch(0, cond, {join, {a}}, {join, {b}});
        auto choice = f.parameter(join, Type::pointer);
        // A selected read must see the writes at the load site, not
        // just the contents of the alternatives at selection time.
        store(f, writing ? choice : a, x, join);
        f.ret(join, load(f, writing ? a : choice, Type::i64, join));
        auto p = lower(m, false);
        optimize(m, 2);
        CHECK(f.locals == (writing ? 2u : 0u));
        vm::Machine before(p), after(lower(m));
        for (Word flag : {0ull, 1ull, 1ull << 63}) {
            Word expected = flag ? 23 : (writing ? 5 : 7);
            CHECK(execute(before, {flag, 23}) == expected);
            CHECK(execute(after, {flag, 23}) == expected);
        }
    }
    for (bool reverse : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("opaque alternative", Type::i64);
        f.locals = 1;
        auto cond = f.parameter(0, Type::i64), unknown = f.parameter(0, Type::pointer);
        auto p = local(f, 0);
        store(f, p, f.constant(0, 17));
        auto choice =
            f.compute(0, Op::SEL, Type::pointer, {cond, reverse ? unknown : p, reverse ? p : unknown});
        f.ret(0, load(f, choice));
        verify(m);
        CHECK(!scalarize(f));
        optimize(m, 2);
        vm::Machine machine(lower(m));
        CHECK(execute(machine, {Word(!reverse), ~Word(0)}) == 17);
        machine.entryFrame()[1] = reverse;
        CHECK(machine.execute().fault == vm::Fault::address);
    }
}

void mixedTypes() {
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("types", Type::u64);
    f.locals = 3;
    Id mask = f.parameter(0, Type::mask), value = f.parameter(0, Type::f64);
    Id g = f.emit(0, {Kind::global, Type::pointer, 1});
    Id p = local(f, 0), q = offset(f, p, 1), r = offset(f, q, 1);
    Id addr = f.compute(0, Op::MOV, Type::pointer, {r});
    store(f, p, g);
    store(f, q, mask);
    store(f, addr, value);
    Id same = f.compute(0, Op::EQ, Type::mask, {load(f, p, Type::pointer), g});
    Id result = f.compute(0, Op::AND, Type::u64, {same, load(f, q, Type::mask)});
    auto other = local(f, 2);
    f.ret(0, f.compute(0, Op::XOR, Type::u64, {result, load(f, other, Type::u64)}));
    vm::Machine before(lower(m));
    CHECK(scalarize(f));
    verify(m);
    // The third cell is read using a different type through an alias.
    // After normalization it has a single, bit-preserving SSA history.
    CHECK(f.scalars == (std::vector<Index>{0, 1, 2}));
    CHECK(!scalarize(f));
    CHECK(promote(f) == 3);
    verify(m);
    CHECK(f.locals == 0);
    vm::Machine after(lower(m));
    constexpr Word bits = 0x7ff8000000001234ull;
    CHECK(execute(before, {~Word(0), bits}) == ~bits);
    CHECK(execute(after, {~Word(0), bits}) == ~bits);
}

void rawWordCopies() {
    using enum Type;
    Module m;
    auto& f = m.functions.emplace_back("copy", f64);
    f.locals = 2;
    const Id tag = f.parameter(0, u64), scalar = f.parameter(0, f64), bits = f.parameter(0, u64);
    const Id src = local(f, 0), dst = offset(f, src, 1);
    const Id write = f.addBlock(), join = f.addBlock();
    store(f, src, bits);
    f.branch(0, tag, {write}, {join});
    store(f, local(f, 0, write), scalar, write);
    f.jump(write, join);
    // The implicit copy uses raw words. A later write to either source
    // alias must not affect the saved value, even across the join.
    store(f, dst, load(f, src, u64, join), join);
    store(f, src, f.constant(join, 0, u64), join);
    f.ret(join, load(f, local(f, 1, join), f64, join));
    vm::Machine before(lower(m, false));
    optimize(m, 2);
    verify(m);
    CHECK(f.locals == 0);
    vm::Machine after(lower(m));
    auto check = [&](Word a, Word b) {
        for (Word flag : {Word(0), Word(1), Word(1) << 63}) {
            const Word wanted = flag ? a : b;
            CHECK(execute(before, {flag, a, b}) == wanted);
            CHECK(execute(after, {flag, a, b}) == wanted);
        }
    };
    check(0x7ff0000000000123ULL, 0x8000000000000000ULL);
    check(0, 0xfff8000000004321ULL);
    std::mt19937_64 random(0x0913);
    for (unsigned n = 0; n < 512; ++n)
        check(random(), random());
}

void indexedRecords() {
    using enum Type;
    std::mt19937_64 random(0xc311);
    for (Op op : {Op::AND, Op::UREM, Op::ULT}) {
        Module m;
        auto& f = m.functions.emplace_back("records", u64);
        f.locals = 4;
        const Id x = f.parameter(0, u64), y = f.parameter(0, u64);
        const Id base = local(f, 0);
        store(f, base, x);
        store(f, offset(f, base, 1), f.constant(0, 11, u64));
        store(f, offset(f, base, 2), y);
        store(f, offset(f, base, 3), f.constant(0, 23, u64));
        const Id two = f.constant(0, 2, u64);
        Id delta;
        if (op == Op::AND)
            delta = f.compute(0, op, u64, {two, x});
        else {
            const Id index = op == Op::ULT ? f.compute(0, Op::NEG, i64, {f.compute(0, op, mask, {x, y})})
                                           : f.compute(0, op, u64, {x, two});
            delta = f.compute(0, Op::MUL, u64, {two, index});
        }
        const Id selected = f.compute(0, Op::ADD, pointer, {delta, base});
        const Id field = f.compute(0, Op::MOV, pointer, {offset(f, selected, 1)});
        const Id picked = load(f, selected, u64);
        const Id before = load(f, field, u64);
        // Keep the address across a branch, but update one of the cells
        // through a distinct local node before loading the same field again.
        const Id write = f.addBlock(), end = f.addBlock();
        f.branch(0, y, {write}, {end});
        store(f, local(f, 3, write), x, write);
        f.jump(write, end);
        const Id after = load(f, field, u64, end);
        const Id product = f.compute(end, Op::MUL, u64, {picked, before});
        f.ret(end, f.compute(end, Op::ADD, u64, {product, after}));

        const auto plain = lower(m);
        CHECK(scalarize(f));
        verify(m);
        for (Id id : {picked, before, after})
            CHECK(f.nodes[id].kind == Kind::compute && f.nodes[id].op == Op::SEL);
        CHECK(!scalarize(f) && promote(f) == 4);
        CHECK(f.locals == 0);
        verify(m);
        optimize(m, 2);
        const auto optimized = lower(m);
        CHECK(optimized.code.size() < plain.code.size());
        vm::Machine original(plain), result(optimized);
        for (unsigned i = 0; i < 512; ++i) {
            const Word a = random(), b = i % 3 ? random() : 0;
            const bool second = op == Op::ULT ? a < b : op == Op::AND ? (a & 2) : (a & 1);
            const Word expected = second ? b * 23 + (b ? a : 23) : a * 11 + 11;
            CHECK(execute(original, {a, b}) == expected);
            CHECK(execute(result, {a, b}) == expected);
        }
    }
}

void selectorEffects() {
    using enum Type;
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("effects", f64);
    f.locals = 2;
    const Id x = f.parameter(0, u64), divisor = f.parameter(0, u64);
    const Id a = f.parameter(0, f64), b = f.parameter(0, f64);
    const Id p = local(f, 0);
    store(f, p, a);
    store(f, offset(f, p, 1), b);
    const Id global = f.emit(0, {Kind::global, pointer, 1});
    store(f, global, x);
    const Id quotient = f.compute(0, Op::UDIV, u64, {x, divisor});
    const Id index = f.compute(0, Op::AND, u64, {quotient, f.constant(0, 1, u64)});
    store(f, global, divisor);
    f.ret(0, load(f, f.compute(0, Op::ADD, pointer, {p, index}), f64));
    const auto plain = lower(m);
    optimize(m, 2);
    CHECK(f.locals == 0);
    const auto optimized = lower(m);
    for (auto* program : {&plain, &optimized}) {
        vm::Machine machine(*program);
        constexpr Word nan = 0x7ff8000000002345ULL, negativeZero = Word(1) << 63;
        CHECK(execute(machine, {20, 5, nan, negativeZero}) == nan);
        CHECK(execute(machine, {15, 5, nan, negativeZero}) == negativeZero);
        CHECK(machine.memory()[adventure::vm::globalBase] == 5);
        machine.entryFrame()[2] = 0;
        CHECK(machine.execute().fault == vm::Fault::divideByZero &&
              machine.memory()[adventure::vm::globalBase] == 15);
    }
}

void unchanged(Module& m) {
    verify(m);
    const auto original = dump(m);
    auto& f = m.functions[0];
    CHECK(!scalarize(f));
    CHECK(dump(m) == original && f.scalars.empty());
    CHECK(!promote(f));
    verify(m);
}

void globalIndices() {
    using enum Type;
    auto test = [](Op op, Word bound, Word x, bool safe, vm::Fault fault, bool aliases = false) {
        Module m;
        m.globals = {0, 1, 2, 3, 4, 5};
        auto& f = m.functions.emplace_back("history", u64);
        f.locals = 2;
        const Id input = f.parameter(0, u64), weight = f.parameter(0, f64);
        const Id src = local(f, 0), copy = offset(f, src, 1);
        store(f, src, weight);
        store(f, copy, load(f, src, u64));
        store(f, f.emit(0, {Kind::global, pointer, 1}), input);
        const Id table = f.emit(0, {Kind::global, pointer, 3});
        const Id index = f.compute(0, op, u64, {input, f.constant(0, bound, u64)});
        const Id slot = f.compute(0, Op::ADD, pointer, {index, table});
        store(f, slot, f.constant(0, 37, u64));
        f.ret(0, f.compute(0, Op::XOR, u64, {load(f, copy, u64), load(f, src, u64)}));
        unchanged(m); // no global bounds without a module
        const auto plain = lower(m, false);
        optimize(m, 2);
        CHECK(f.locals == (safe ? 0u : 2u));
        const auto optimized = lower(m);
        for (auto* program : {&plain, &optimized}) {
            vm::Machine machine(*program);
            constexpr Word payload = 0xfff8000000001033ULL;
            machine.entryFrame()[1] = x;
            machine.entryFrame()[2] = payload;
            CHECK(machine.execute().fault == fault);
            CHECK(machine.memory()[adventure::vm::globalBase] == x);
            if (fault == vm::Fault::none) {
                CHECK(machine.entryFrame()[0] == (aliases ? 37 ^ payload : 0));
                if (safe) CHECK(machine.memory()[adventure::vm::globalBase + 5] == 37);
            }
        }
    };
    using enum vm::Fault;
    test(Op::AND, 3, 7, true, none);
    test(Op::UREM, 4, 7, true, none);
    // Global 3 + 7 aliases local zero after six globals, the return
    // slot and two arguments. The base by itself proves nothing.
    test(Op::AND, 7, 7, false, none, true);
    test(Op::UREM, 8, 7, false, none, true);
    test(Op::AND, Word(1) << 40, Word(1) << 40, false, address);
    test(Op::SREM, 4, Word(-3), false, none); // aliases writable metadata
    test(Op::SREM, 100, Word(-66), false, address);
    test(Op::UREM, 0, 7, false, divideByZero);
}

void subtractedMasks() {
    using enum Type;
    for (Op op : {Op::SLT, Op::BTEST, Op::FLT, Op::NOP}) {
        Module m;
        auto& f = m.functions.emplace_back("mask index", u64);
        f.locals = 2;
        Id x = f.parameter(0, op == Op::NOP ? mask : u64);
        Id y = f.parameter(0, u64);
        Id index = op == Op::NOP ? x : f.compute(0, op, mask, {x, y});
        Id base = local(f, 0);
        store(f, base, x);
        store(f, local(f, 1), y);
        f.ret(0, load(f, f.compute(0, Op::SUB, pointer, {base, index}), u64));
        if (op == Op::NOP) {
            unchanged(m); // a mask-typed parameter can be any 64-bit word
            continue;
        }
        vm::Machine before(lower(m));
        CHECK(scalarize(f));
        verify(m);
        optimize(m, 2);
        vm::Machine after(lower(m));
        for (Word a : {Word(0), ~Word(0), Word(5), Word(0x8000000000000000ULL)})
            for (Word b : {Word(1), Word(2), Word(63), Word(0x7ff8000000000001ULL)})
                CHECK(execute(before, {a, b}) == execute(after, {a, b}));
    }
}

void rejectIndices() {
    using enum Type;
    Module signedIndex;
    auto& f = signedIndex.functions.emplace_back("remainder", i64);
    f.locals = 3;
    Id arg = f.parameter(0, i64), base = local(f, 1);
    for (Index i = 0; i < 3; ++i)
        store(f, local(f, i), f.constant(0, i + 10));
    Id delta = f.compute(0, Op::SREM, i64, {arg, f.constant(0, 2)});
    f.ret(0, load(f, f.compute(0, Op::ADD, pointer, {base, delta})));
    unchanged(signedIndex);
    optimize(signedIndex, 2);
    vm::Machine machine(lower(signedIndex));
    CHECK(execute(machine, {Word(-3)}) == 10);
    CHECK(execute(machine, {4}) == 11);
    CHECK(execute(machine, {5}) == 12);

    auto reject = [](auto makeIndex) {
        Module m;
        auto& fn = m.functions.emplace_back("reject", i64);
        fn.locals = 4;
        Id x = fn.parameter(0, u64);
        Id index = makeIndex(fn, x);
        Id ptr = fn.compute(0, Op::ADD, pointer, {local(fn, 0), index});
        fn.ret(0, load(fn, ptr));
        unchanged(m);
        return m;
    };
    reject([](Function& f, Id x) { return f.compute(0, Op::AND, u64, {x, f.constant(0, 3)}); });
    reject([](Function& f, Id x) { return f.compute(0, Op::UREM, u64, {x, f.constant(0, 3)}); });
    reject([](Function& f, Id) { return f.compute(0, Op::NEG, i64, {f.parameter(0, mask)}); });
    reject([](Function& f, Id x) {
        auto choice = f.compute(0, Op::AND, u64, {x, f.constant(0, 2)});
        return f.compute(0, Op::MUL, u64, {choice, f.constant(0, (Word(1) << 63) + 1)});
    });
    auto outside = reject(
        [](Function& f, Id x) { return f.compute(0, Op::AND, u64, {x, f.constant(0, Word(1) << 32)}); });
    optimize(outside, 2);
    vm::Machine bad(lower(outside));
    bad.entryFrame()[1] = ~Word(0);
    CHECK(bad.execute().fault == vm::Fault::address);
}

void rejectUses() {
    using enum Type;
    auto reject = [](auto use) {
        Module m;
        auto& f = m.functions.emplace_back("reject", i64);
        f.locals = 2;
        const Id index = f.compute(0, Op::AND, i64, {f.parameter(0, i64), f.constant(0, 1)});
        const Id p = f.compute(0, Op::ADD, pointer, {local(f, 0), index});
        const Id value = load(f, p);
        use(f, p, value);
        f.ret(0, value);
        unchanged(m);
    };
    // Only one of the shifted addresses would be in the frame.
    reject([](Function& f, Id p, Id) { load(f, offset(f, p, 1)); });
    reject([](Function& f, Id p, Id) { load(f, f.compute(0, Op::SUB, pointer, {p, f.constant(0, 1)})); });
    reject([](Function& f, Id p, Id value) { store(f, p, value); });
    reject([](Function& f, Id p, Id) { f.compute(0, Op::MOV, u64, {p}); });
    reject([](Function& f, Id, Id) { load(f, local(f, 1), f64); });
    reject([](Function& f, Id, Id value) { store(f, f.parameter(0, pointer), value); });
}

void aliasing() {
    for (bool indirect : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("alias", Type::i64);
        f.locals = 2;
        Id arg = f.parameter(0, indirect ? Type::pointer : Type::i64);
        Id a = local(f, 0), b = offset(f, a, 1);
        store(f, a, f.constant(0, 5));
        store(f, b, f.constant(0, 7));
        auto p = indirect ? arg : f.compute(0, Op::ADD, Type::pointer, {a, arg});
        store(f, p, f.constant(0, 42));
        f.ret(0, load(f, local(f, 1)));
        unchanged(m);
        vm::Machine machine(lower(m));
        // Entry frame starts at globalBase with a return slot and one argument.
        CHECK(execute(machine, {indirect ? vm::globalBase + 2 : 0u}) == 7);
        CHECK(execute(machine, {indirect ? vm::globalBase + 3 : 1u}) == 42);
        if (indirect) {
            machine.entryFrame()[1] = 0;
            CHECK(machine.execute().fault == vm::Fault::address);
        }
    }
}

void calleeAliases() {
    using enum Type;
    for (bool indexed : {false, true}) {
        for (bool indirect : {false, true}) {
            Module m;
            auto& f = m.functions.emplace_back("caller", i64);
            f.locals = 2;
            const Id destination = f.parameter(0, pointer), x = f.parameter(0, i64);
            const Id a = local(f, 0);
            store(f, a, f.constant(0, 11));
            store(f, local(f, 1), f.constant(0, 12));
            if (indirect) {
                const Id target = f.emit(0, {Kind::function, pointer, 1});
                f.emit(0, {Kind::callIndirect, unit, 0, {target, destination}});
            } else {
                f.emit(0, {Kind::call, unit, 1, {destination}});
            }
            Id selected = a;
            if (indexed) {
                Id index = f.compute(0, Op::AND, i64, {x, f.constant(0, 1)});
                selected = f.compute(0, Op::ADD, pointer, {a, index});
            }
            f.ret(0, load(f, selected));
            auto& write = m.functions.emplace_back("write");
            store(write, write.parameter(0, pointer), write.constant(0, 42));
            write.ret(0);
            unchanged(m);
            vm::Machine plain(lower(m));
            optimize(m, 2);
            vm::Machine optimized(lower(m));
            // Address globalBase+3 points to the first local in the entry frame.
            for (Word index : {0, 1}) {
                const Word expected = indexed || !index ? 42 : 11;
                CHECK(execute(plain, {vm::globalBase + 3 + index, index}) == expected);
                CHECK(execute(optimized, {vm::globalBase + 3 + index, index}) == expected);
            }
        }
    }
}

void systemObservesMemory() {
    Module m;
    auto& f = m.functions.emplace_back("observer", Type::i64);
    f.locals = 2;
    const Id x = f.parameter(0, Type::i64), base = local(f, 0);
    store(f, base, f.constant(0, 13));
    store(f, offset(f, base, 1), f.constant(0, 21));
    probes::emit(f, 0, Type::unit, 0, {});
    const Id index = f.compute(0, Op::AND, Type::i64, {x, f.constant(0, 1)});
    f.ret(0, load(f, f.compute(0, Op::ADD, Type::pointer, {base, index})));
    unchanged(m);
    optimize(m, 2);
    Word observed = 0;
    vm::Machine machine(lower(m), {}, {probes::handler(0, 1, [&](auto, auto) {
                            observed = machine.memory()[adventure::vm::globalBase + 2];
                            return true;
                        })});
    CHECK(execute(machine, {1}) == 21 && observed == 13);
}

void passedAddresses() {
    using enum Type;
    for (bool indexed : {false, true}) {
        for (bool indirect : {false, true}) {
            Module m;
            auto& f = m.functions.emplace_back("caller", i64);
            f.locals = 2;
            const Id x = f.parameter(0, i64);
            const Id a = local(f, 0);
            store(f, a, f.constant(0, 11));
            store(f, local(f, 1), f.constant(0, 12));
            // Pass an actual object address through an integer round trip.
            const Id bits = f.compute(0, Op::MOV, u64, {a});
            const Id destination = f.compute(0, Op::MOV, pointer, {bits});
            if (indirect) {
                const Id target = f.emit(0, {Kind::function, pointer, 1});
                f.emit(0, {Kind::callIndirect, unit, 0, {target, destination}});
            } else {
                f.emit(0, {Kind::call, unit, 1, {destination}});
            }
            Id selected = a;
            if (indexed) {
                Id index = f.compute(0, Op::AND, i64, {x, f.constant(0, 1)});
                selected = f.compute(0, Op::ADD, pointer, {a, index});
            }
            f.ret(0, load(f, selected));
            auto& write = m.functions.emplace_back("write");
            store(write, write.parameter(0, pointer), write.constant(0, 42));
            write.ret(0);
            unchanged(m);
            vm::Machine plain(lower(m));
            optimize(m, 2);
            vm::Machine optimized(lower(m));
            for (Word index : {0, 1}) {
                const Word expected = indexed && index ? 12 : 42;
                CHECK(execute(plain, {index}) == expected);
                CHECK(execute(optimized, {index}) == expected);
            }
        }
    }
}

void systemReceivesAddress() {
    using enum Type;
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("observer", i64);
    f.locals = 3;
    f.scalars = {0};
    const Id x = f.parameter(0, i64), tmp = local(f, 0), base = local(f, 1);
    const Id global = f.emit(0, {Kind::global, pointer, 1});
    store(f, tmp, x);
    store(f, base, f.constant(0, 13));
    store(f, offset(f, base, 1), f.constant(0, 21));
    store(f, global, f.constant(0, 7));
    probes::emit(f, 0, unit, 0, {base});
    store(f, global, f.constant(0, 9));
    const Id index = f.compute(0, Op::AND, i64, {load(f, tmp), f.constant(0, 1)});
    f.ret(0, load(f, f.compute(0, Op::ADD, pointer, {base, index})));
    for (unsigned level : {0, 1, 2}) {
        auto copy = m;
        optimize(copy, level);
        CHECK(copy.functions[0].locals == (level ? 3u : 4u));
        bool accept = true;
        unsigned calls = 0;
        vm::Machine machine(lower(copy, level != 0), {}, {probes::handler(1, 1, [&](auto input, auto) {
                                // Read through the supplied address, even after packing the frame.
                                CHECK(input[0] && input[0] < machine.memory().size());
                                CHECK(machine.memory()[input[0]] == 13 &&
                                      machine.memory()[adventure::vm::globalBase] == 7);
                                ++calls;
                                return accept;
                            })});
        CHECK(execute(machine, {1}) == 21 && machine.memory()[adventure::vm::globalBase] == 9);
        accept = false;
        CHECK(machine.execute().fault == vm::Fault::system &&
              machine.memory()[adventure::vm::globalBase] == 7);
        CHECK(calls == 2);
    }
}

// The caller must consider the effects of both the recursive relay and
// its leaf. All variants produce the same value for these valid inputs.
void callGraph() {
    using enum Type;
    enum class Leaf { directGlobal, pointerArgument, unknownQuery, field, overflow };
    for (auto kind :
         {Leaf::directGlobal, Leaf::pointerArgument, Leaf::unknownQuery, Leaf::field, Leaf::overflow}) {
        Module m;
        m.globals = {5};
        auto& f = m.functions.emplace_back("caller", i64);
        f.locals = 2;
        Id arg = f.parameter(0, pointer), index = f.parameter(0, i64);
        Id base = local(f, 0);
        store(f, base, f.constant(0, 12));
        store(f, local(f, 1), f.constant(0, 32));
        Id score = f.emit(0, {Kind::call, i64, 1, {arg, f.constant(0, 3)}});
        Id bit = f.compute(0, Op::AND, i64, {index, f.constant(0, 1)});
        Id p = f.compute(0, Op::ADD, pointer, {base, bit});
        f.ret(0, f.compute(0, Op::ADD, i64, {score, load(f, p)}));

        auto& relay = m.functions.emplace_back("relay", i64);
        Id address = relay.parameter(0, pointer), depth = relay.parameter(0, i64);
        Id again = relay.addBlock(), done = relay.addBlock();
        Id one = relay.constant(0, 1);
        relay.branch(0, depth, {again}, {done});
        Id prior = relay.compute(again, Op::SUB, i64, {depth, one});
        Id value = relay.emit(again, {Kind::call, i64, 1, {address, prior}});
        relay.ret(again, relay.compute(again, Op::ADD, i64, {value, one}));
        relay.ret(done, relay.emit(done, {Kind::call, i64, 2, {address}}));

        auto& leaf = m.functions.emplace_back("leaf", i64);
        Id q = leaf.parameter(0, pointer);
        if (kind == Leaf::directGlobal || kind == Leaf::pointerArgument) {
            if (kind == Leaf::directGlobal) q = leaf.emit(0, {Kind::global, pointer, 1});
            leaf.ret(0, load(leaf, q));
        } else if (kind == Leaf::field || kind == Leaf::overflow) {
            // Check the original word before narrowing to a cell index.
            leaf.locals = 2;
            Word delta = kind == Leaf::field ? 1 : (Word(1) << 40) + 1;
            Id field = offset(leaf, local(leaf, 0), delta);
            store(leaf, field, leaf.constant(0, 5));
            leaf.ret(0, load(leaf, field));
        } else {
            leaf.ret(0, probes::emit(leaf, 0, i64, 0));
        }
        unchanged(m); // No information about callees when run in isolation.
        optimize(m, 2);
        bool safe = kind == Leaf::directGlobal || kind == Leaf::field;
        CHECK(m.functions[0].locals == (safe ? 0u : 2u));
        vm::Machine machine(lower(m), {}, {probes::handler(0, 1, [](auto, auto output) {
                                output[0] = 5;
                                return true;
                            })});
        if (kind == Leaf::overflow) {
            CHECK(machine.execute().fault == vm::Fault::address);
            continue;
        }
        CHECK(execute(machine, {vm::globalBase, 0}) == 20);
        CHECK(execute(machine, {vm::globalBase, 1}) == 40);
    }
}

void escapes() {
    auto reject = [](auto use) {
        Module m;
        m.globals = {0};
        auto& f = m.functions.emplace_back("escape", Type::pointer);
        f.locals = 2;
        Id a = local(f, 0), b = offset(f, a, 1);
        store(f, a, f.constant(0, 7));
        store(f, b, f.constant(0, 9));
        use(m, f, b);
        if (f.blocks[0].end.kind == End::missing) f.ret(0, f.constant(0, 0, Type::pointer));
        unchanged(m);
    };
    reject([](Module&, Function& f, Id b) { f.ret(0, b); });
    reject([](Module&, Function& f, Id b) { store(f, f.emit(0, {Kind::global, Type::pointer, 1}), b); });
    reject([](Module&, Function& f, Id b) { f.compute(0, Op::MOV, Type::u64, {b}); });
    reject([](Module&, Function& f, Id b) { probes::emit(f, 0, Type::unit, 0, {b}); });
    reject([](Module&, Function& f, Id b) {
        auto join = f.addBlock();
        f.jump(0, join, {b});
        f.ret(join, f.parameter(join, Type::pointer));
    });
    reject([](Module&, Function& f, Id b) { offset(f, b, 1); }); // one past the frame
    reject([](Module&, Function& f, Id b) { offset(f, b, Word(1) << 32); });
    reject([](Module&, Function& f, Id b) { offset(f, b, ~Word(0)); }); // unsigned wraparound
    reject([](Module&, Function& f, Id b) { f.compute(0, Op::SUB, Type::pointer, {b, f.constant(0, 2)}); });
    reject([](Module&, Function& f, Id b) { f.compute(0, Op::SUB, Type::pointer, {f.constant(0, 1), b}); });
}
} // namespace

int main() {
    nestedFields();
    selectedAddresses();
    mixedTypes();
    rawWordCopies();
    indexedRecords();
    subtractedMasks();
    selectorEffects();
    rejectIndices();
    globalIndices();
    rejectUses();
    aliasing();
    calleeAliases();
    passedAddresses();
    callGraph();
    systemReceivesAddress();
    systemObservesMemory();
    escapes();
    std::cout << "Local aggregate scalarization checks passed\n";
}
