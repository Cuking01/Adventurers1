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
            CHECK(before.memory()[1] == last && after.memory()[1] == last);
        }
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
    CHECK(f.scalars == (std::vector<Index>{0, 1}));
    CHECK(promote(f) == 2);
    verify(m);
    CHECK(f.locals == 1 && f.nodes[addr].data == 0 && f.nodes[other].data == 0);
    vm::Machine after(lower(m));
    constexpr Word bits = 0x7ff8000000001234ull;
    CHECK(execute(before, {~Word(0), bits}) == ~bits);
    CHECK(execute(after, {~Word(0), bits}) == ~bits);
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
        CHECK(machine.memory()[1] == 5);
        machine.entryFrame()[2] = 0;
        CHECK(machine.execute().fault == vm::Fault::divideByZero && machine.memory()[1] == 15);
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
        // Entry frame starts at 1 with a return slot and one argument.
        CHECK(execute(machine, {indirect ? 3u : 0u}) == 7);
        CHECK(execute(machine, {indirect ? 4u : 1u}) == 42);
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
            // Address 4 points to the first local in the entry frame.
            for (Word index : {0, 1}) {
                const Word expected = indexed || !index ? 42 : 11;
                CHECK(execute(plain, {4 + index, index}) == expected);
                CHECK(execute(optimized, {4 + index, index}) == expected);
            }
        }
    }
}

void systemObservesMemory() {
    Module m;
    m.systems.push_back({"observe", {}});
    auto& f = m.functions.emplace_back("observer", Type::i64);
    f.locals = 2;
    const Id x = f.parameter(0, Type::i64), base = local(f, 0);
    store(f, base, f.constant(0, 13));
    store(f, offset(f, base, 1), f.constant(0, 21));
    f.emit(0, {Kind::system, Type::unit, 0, {}});
    const Id index = f.compute(0, Op::AND, Type::i64, {x, f.constant(0, 1)});
    f.ret(0, load(f, f.compute(0, Op::ADD, Type::pointer, {base, index})));
    unchanged(m);
    optimize(m, 2);
    Word observed = 0;
    vm::Machine machine(lower(m), {}, {{0, 0, 1, [&](auto, auto) {
                                            observed = machine.memory()[3];
                                            return true;
                                        }}});
    CHECK(execute(machine, {1}) == 21 && observed == 13);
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
    reject([](Module& m, Function& f, Id b) {
        m.systems.push_back({"observe", {Type::pointer}});
        f.emit(0, {Kind::system, Type::unit, 0, {b}});
    });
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
    mixedTypes();
    indexedRecords();
    selectorEffects();
    rejectIndices();
    rejectUses();
    aliasing();
    calleeAliases();
    systemObservesMemory();
    escapes();
    std::cout << "Local aggregate scalarization checks passed\n";
}
