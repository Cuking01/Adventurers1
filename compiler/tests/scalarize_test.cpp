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

void unchanged(Module& m) {
    verify(m);
    const auto original = dump(m);
    auto& f = m.functions[0];
    CHECK(!scalarize(f));
    CHECK(dump(m) == original && f.scalars.empty());
    CHECK(!promote(f));
    verify(m);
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
    aliasing();
    escapes();
    std::cout << "Local aggregate scalarization checks passed\n";
}
