#include "advcc/optimize.hpp"

#include <array>
#include <bit>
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
constexpr Word sign = Word(1) << 63, all = ~Word(0);
constexpr Word boundaries[]{0, 1, 2, 63, 64, sign - 1, sign, sign + 1, all - 1, all};
constexpr Op comparisons[]{Op::ULT, Op::ULE, Op::SLT, Op::SLE, Op::EQ, Op::NE};

vm::Program finish(Module& m) {
    verify(m);
    std::vector<PassReport> reports;
    simplify(m, reports);
    simplifyCFG(m.functions.front());
    verify(m);
    return lower(m);
}

Word execute(vm::Machine& vm, Word x) {
    vm.entryFrame()[1] = x;
    CHECK(vm.execute());
    return vm.entryFrame()[0];
}

void bounded() {
    Module m;
    auto& f = m.functions.emplace_back("lane", Type::mask);
    Id x = f.parameter(0, Type::u64);
    auto op = [&](Op code, Id arg, Word value, Type type = Type::u64) {
        return f.compute(0, code, type, {arg, f.constant(0, value)});
    };
    Id bits = op(Op::AND, x, 127), level = op(Op::SUB, bits, 64, Type::i64);
    Id lane = op(Op::UREM, x, 5);
    Id flags = op(Op::OR, op(Op::SHL, x, 66), 2);
    const std::array checks{
        op(Op::ULT, bits, 128, Type::mask), op(Op::SLE, level, 63, Type::mask),
        op(Op::SLT, level, 64, Type::mask), op(Op::ULT, lane, 5, Type::mask),
        op(Op::NE, flags, 7, Type::mask),   op(Op::EQ, op(Op::AND, flags, 3), 2, Type::mask)};
    Id sum = checks[0];
    for (std::size_t i = 1; i < checks.size(); ++i)
        sum = f.compute(0, Op::AND, Type::mask, {sum, checks[i]});
    f.ret(0, sum);
    auto before = lower(m);
    CHECK(simplifyRanges(f));
    for (auto check : checks)
        CHECK(f.nodes[check].kind == Kind::constant && f.nodes[check].data == all);
    auto after = finish(m);
    CHECK(after.code.size() < before.code.size());
    vm::Machine a(before), b(after);
    for (Word value : boundaries)
        CHECK(execute(a, value) == all && execute(b, value) == all);
}

void thresholds() {
    for (bool biased : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("thresholds", Type::mask);
        Id x = f.parameter(0, Type::u64);
        Id cutoff = f.constant(0, 42), low = f.constant(0, biased ? all : 11);
        Id hit = f.addBlock(), miss = f.addBlock();
        Id test = f.compute(0, biased ? Op::SLT : Op::ULT, Type::mask, {x, cutoff});
        f.branch(0, test, {hit}, {miss});
        auto le = biased ? Op::SLE : Op::ULE;
        Id yes = f.compute(hit, le, Type::mask, {x, cutoff});
        Id no = f.compute(miss, le, Type::mask, {x, low});
        f.ret(hit, yes);
        f.ret(miss, no);
        vm::Machine before(lower(m));
        CHECK(simplifyRanges(f));
        CHECK(f.nodes[yes].kind == Kind::constant && f.nodes[yes].data == all);
        CHECK(f.nodes[no].kind == Kind::constant && f.nodes[no].data == 0);
        vm::Machine after(finish(m));
        for (Word v : {Word(0), Word(41), Word(42), Word(43), sign - 1, sign, all}) {
            auto expected = (v < 42 || (biased && v >= sign)) ? all : Word(0);
            CHECK(execute(before, v) == expected && execute(after, v) == expected);
        }
    }
}

void scopes() {
    Module m;
    auto& f = m.functions.emplace_back("flags", Type::u64);
    Id enabled = f.addBlock(), disabled = f.addBlock(), again = f.addBlock(), unexpected = f.addBlock();
    Id join = f.addBlock(), exit = f.addBlock();
    Id x = f.parameter(0, Type::u64);
    Id flag = f.compute(0, Op::AND, Type::u64, {x, f.constant(0, 4)});
    Id test = f.compute(0, Op::EQ, Type::mask, {flag, f.constant(0, 0)});
    Id normalized = f.compute(0, Op::NEG, Type::i64, {test});
    f.branch(0, normalized, {disabled}, {enabled});
    Id group = f.compute(enabled, Op::AND, Type::u64, {x, f.constant(enabled, 12)});
    f.branch(enabled, group, {again}, {unexpected});
    f.branch(again, normalized, {unexpected}, {join, {f.constant(again, 7, Type::u64)}});
    Id clear = f.compute(disabled, Op::AND, Type::u64, {x, f.constant(disabled, 4)});
    f.branch(disabled, clear, {unexpected}, {join, {f.constant(disabled, 2, Type::u64)}});
    f.blocks[unexpected].end = {End::trap, x};
    // Neither sibling's facts hold at the join. The parallel edges from
    // join to exit also carry different arguments despite a common target.
    Id part = f.parameter(join, Type::u64);
    f.branch(join, test, {exit, {f.constant(join, 8, Type::u64)}}, {exit, {part}});
    Id value = f.parameter(exit, Type::u64);
    f.ret(exit, f.compute(exit, Op::ADD, Type::u64, {value, part}));
    auto before = lower(m);
    CHECK(simplifyRanges(f));
    CHECK(f.blocks[0].end.value == flag && f.blocks[0].end.yes.block == enabled);
    for (Id b : {enabled, again, disabled})
        CHECK(f.blocks[b].end.kind == End::jump);
    CHECK(f.blocks[join].end.kind == End::branch);
    auto after = finish(m);
    CHECK(after.code.size() < before.code.size());
    vm::Machine a(before), b(after);
    for (Word i = 0; i < 256; ++i) {
        const Word expected = (i & 4) ? 14 : 10;
        CHECK(execute(a, i) == expected && execute(b, i) == expected);
    }
}

void loop() {
    Module m;
    auto& f = m.functions.emplace_back("induction", Type::u64);
    Id header = f.addBlock(), body = f.addBlock(), next = f.addBlock(), done = f.addBlock();
    Id n = f.parameter(0, Type::u64);
    f.jump(0, header, {f.constant(0, 0, Type::u64)});
    Id i = f.parameter(header, Type::u64);
    Id more = f.compute(header, Op::ULT, Type::mask, {i, n});
    f.branch(header, more, {body}, {done});
    f.branch(body, more, {next}, {done});
    f.jump(next, header, {f.compute(next, Op::ADD, Type::u64, {i, f.constant(next, 1)})});
    f.ret(done, i);
    auto before = lower(m);
    CHECK(simplifyRanges(f));
    CHECK(f.blocks[header].end.kind == End::branch && f.blocks[body].end.kind == End::jump);
    vm::Machine a(before), b(finish(m));
    for (Word count = 0; count <= 32; ++count)
        CHECK(execute(a, count) == count && execute(b, count) == count);
}

void fixedTrips() {
    // The store and potentially trapping load must execute once per original
    // iteration, including when the entire loop is skipped. Both the index
    // and the guard escape to the final block.
    using enum Op;
    struct Case {
        Word start, limit;
        Op compare, step;
        bool positive, single;
    };
    constexpr Case cases[]{
        {0, 1, ULT, ADD, true, true}, {all, 0, NE, ADD, true, true},
        {sign, sign + 1, EQ, ADD, false, true}, {1, 0, ULE, SUB, false, true},
        {sign - 1, sign - 2, SLE, SUB, false, true}, {0, 2, ULT, ADD, true, false},
        {2, 0, NE, SUB, true, false}, {1, 1, ULT, ADD, true, false}};
    for (auto [start, limit, op, step, positive, single] : cases) {
        Module m;
        auto& f = m.functions.emplace_back("fixed copy", Type::u64);
        auto h = f.addBlock(), b = f.addBlock(), done = f.addBlock(), skip = f.addBlock();
        auto ptr = f.parameter(0, Type::pointer), initial = f.constant(0, start, Type::u64);
        auto one = f.constant(0, 1, Type::u64);
        auto p = f.parameter(h, Type::u64);
        // An inline literal may share a definition with the increment.
        auto bound = f.constant(positive ? h : 0, limit, Type::u64);
        auto cell = f.emit(0, {Kind::local, Type::pointer, f.locals++});
        f.emit(0, {Kind::store, Type::unit, 0, {cell, one}});
        f.branch(0, ptr, {h, {initial}}, {skip});
        f.ret(skip, one);
        auto test = f.compute(h, op, Type::mask, {p, bound});
        auto guard = positive ? f.compute(h, NEG, Type::u64, {test}) : test;
        f.branch(h, guard, {positive ? b : done}, {positive ? done : b});
        auto input = f.emit(b, {Kind::load, Type::u64, 0, {ptr}});
        auto old = f.emit(b, {Kind::load, Type::u64, 0, {cell}});
        auto value = f.compute(b, IADD3, Type::u64, {old, p, input});
        f.emit(b, {Kind::store, Type::unit, 0, {cell, value}});
        f.jump(b, h, {f.compute(b, step, Type::u64, {p, limit == 1 ? bound : one})});
        auto result = f.emit(done, {Kind::load, Type::u64, 0, {cell}});
        f.ret(done, f.compute(done, IADD3, Type::u64, {result, p, test}));
        auto before = lower(m);
        simplifyRanges(f);
        CHECK((f.blocks[h].end.kind == End::jump) == single);
        auto after = finish(m);
        for (Word address : {Word{0}, Word{1}, all}) {
            vm::Machine a(before), b(after);
            a.entryFrame()[1] = b.entryFrame()[1] = address;
            auto first = a.execute(), second = b.execute();
            CHECK(first.fault == second.fault);
            CHECK(bool(first) == (address != all || start == limit));
            if (first) CHECK(a.entryFrame()[0] == b.entryFrame()[0]);
        }
    }
}

void rawValues() {
    Module m;
    auto& f = m.functions.emplace_back("raw_masks", Type::mask);
    Id x = f.parameter(0, Type::mask);
    Id neg = f.compute(0, Op::NEG, Type::i64, {x});
    f.ret(0, f.compute(0, Op::ULE, Type::mask, {neg, f.constant(0, 1)}));
    CHECK(!simplifyRanges(f)); // the input may be any raw cell
    vm::Machine raw(finish(m));
    for (Word value : boundaries)
        CHECK(execute(raw, value) == ((value == 0 || value == all) ? all : 0));

    Module fp;
    auto& g = fp.functions.emplace_back("nan", Type::u64);
    Id a = g.parameter(0, Type::f64), yes = g.addBlock(), no = g.addBlock();
    Id same = g.compute(0, Op::FEQ, Type::mask, {a, a});
    g.branch(0, g.compute(0, Op::NEG, Type::i64, {same}), {yes}, {no});
    g.ret(yes, g.constant(yes, 1, Type::u64));
    g.ret(no, g.constant(no, 0, Type::u64));
    CHECK(simplifyRanges(g));
    CHECK(g.blocks[0].end.kind == End::branch && g.blocks[0].end.value == same);
    vm::Machine floating(finish(fp));
    CHECK(execute(floating, 0x7ff8000000001234ull) == 0);
    CHECK(execute(floating, sign) == 1);
}

void addressChecks() {
    // Pointer type alone promises nothing. Only the edge that actually
    // accessed the cell can skip the subsequent zero check.
    for (bool load : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("validated cell", Type::u64);
        auto flag = f.parameter(0, Type::u64), p = f.parameter(0, Type::pointer);
        auto access = f.addBlock(), skip = f.addBlock(), yes = f.addBlock(), no = f.addBlock();
        auto zero = f.constant(0, 0, Type::pointer);
        f.branch(0, flag, {access}, {skip});
        if (load) f.emit(access, {Kind::load, Type::u64, 0, {p}});
        else f.emit(access, {Kind::store, Type::unit, 0, {p, flag}});
        for (Id b : {access, skip})
            f.branch(b, f.compute(b, Op::NE, Type::mask, {p, zero}), {yes}, {no});
        f.ret(yes, f.constant(yes, 7, Type::u64));
        f.ret(no, f.constant(no, 9, Type::u64));
        auto before = lower(m);
        CHECK(simplifyRanges(f));
        CHECK(f.blocks[access].end.kind == End::jump && f.blocks[access].end.yes.block == yes);
        CHECK(f.blocks[skip].end.kind == End::branch);
        auto after = finish(m);
        for (Word addr : {Word{0}, Word{1}, Word{1} << 32, all}) {
            for (Word perform : {0, 1}) {
                vm::Machine a(before), b(after);
                a.entryFrame()[1] = b.entryFrame()[1] = perform;
                a.entryFrame()[2] = b.entryFrame()[2] = addr;
                auto first = a.execute(), second = b.execute();
                CHECK(first.fault == second.fault);
                if (perform && addr != 1) CHECK(second.fault == vm::Fault::address);
                else CHECK(second && a.entryFrame()[0] == b.entryFrame()[0]);
            }
        }
    }
}

void effects() {
    // Proving a comparison must not remove faults from evaluating its operand.
    for (bool pointer : {false, true}) {
        Module m;
        m.globals = {0};
        auto& f = m.functions.emplace_back("fault", Type::u64);
        Id arg = f.parameter(0, pointer ? Type::pointer : Type::u64);
        Id g = f.emit(0, {Kind::global, Type::pointer, 1});
        f.emit(0, {Kind::store, Type::unit, 0, {g, f.constant(0, 23)}});
        Id value = pointer ? f.emit(0, {Kind::load, Type::u64, 0, {arg}})
                           : f.compute(0, Op::UDIV, Type::u64, {f.constant(0, 1), arg});
        Id small = f.compute(0, Op::AND, Type::u64, {value, f.constant(0, 15)});
        Id ok = f.compute(0, Op::ULT, Type::mask, {small, f.constant(0, 16)});
        Id yes = f.addBlock(), no = f.addBlock();
        f.branch(0, ok, {yes}, {no});
        f.ret(yes, f.constant(yes, 7, Type::u64));
        f.ret(no, f.constant(no, 8, Type::u64));
        auto before = lower(m);
        CHECK(simplifyRanges(f) && f.blocks[0].end.kind == End::jump);
        auto after = finish(m);
        for (auto p : {&before, &after}) {
            vm::Machine vm(*p);
            CHECK(vm.execute().fault == (pointer ? vm::Fault::address : vm::Fault::divideByZero));
            CHECK(vm.memory()[adventure::vm::globalBase] == 23);
            vm::Machine fresh(*p);
            CHECK(execute(fresh, vm::globalBase) == 7);
        }
    }

    // Facts about a previous load of a global do not describe a fresh
    // load at that address. The indirect store can alias either global.
    Module m;
    m.globals = {0, 0};
    auto& f = m.functions.emplace_back("alias", Type::u64);
    Id arg = f.parameter(0, Type::pointer);
    Id g = f.emit(0, {Kind::global, Type::pointer, 1});
    Id old = f.emit(0, {Kind::load, Type::u64, 0, {g}});
    Id write = f.addBlock(), set = f.addBlock(), clear = f.addBlock();
    f.branch(0, old, {set}, {write});
    f.emit(write, {Kind::store, Type::unit, 0, {arg, f.constant(write, 9)}});
    Id fresh = f.emit(write, {Kind::load, Type::u64, 0, {g}});
    f.branch(write, fresh, {set}, {clear});
    f.ret(set, f.constant(set, 1, Type::u64));
    f.ret(clear, f.constant(clear, 0, Type::u64));
    CHECK(!simplifyRanges(f));
    vm::Machine vm(finish(m));
    CHECK(execute(vm, vm::globalBase + 1) == 0);
    CHECK(execute(vm, vm::globalBase) == 1);
}

// Both evaluation orders, four ways of spelling the endpoints and both
// short-circuit operators. Test masks as well as normalized C++ bools.
void intervals() {
    using enum Type;
    struct Span {
        bool biased;
        Word lo, hi;
    };
    for (Span span : {Span{false, 65, 90}, Span{false, sign - 5, sign + 2}, Span{false, all - 9, all - 1},
                      Span{true, -Word(7), 13}, Span{true, sign + 1, sign + 5}, Span{true, 5, 5}}) {
        for (unsigned form = 0; form != 32; ++form) {
            Module m;
            const bool invert = form & 1, normalize = form & 2, reverse = form & 4;
            const Type type = span.biased ? i64 : u64;
            auto& f = m.functions.emplace_back("interval", normalize ? i64 : mask);
            Id x = f.parameter(0, type), second = f.addBlock(), join = f.addBlock();
            Id out = f.parameter(join, f.result);
            f.ret(join, out);
            auto compare = [&](Id b, bool lower, bool exclusive) {
                Word k = lower ? span.lo : span.hi;
                if (exclusive) k += lower ? all : 1;
                const Id y = f.constant(b, k, type);
                const bool strict = exclusive != invert;
                Op op = span.biased ? (strict ? Op::SLT : Op::SLE) : (strict ? Op::ULT : Op::ULE);
                return f.compute(b, op, mask,
                                 lower != invert ? std::vector<Id>{y, x} : std::vector<Id>{x, y});
            };
            auto result = [&](Id b, Id cmp) { return normalize ? f.compute(b, Op::NEG, i64, {cmp}) : cmp; };
            Id first = compare(0, !reverse, form & 8);
            Edge skip{join, {result(0, first)}}, via{second};
            f.branch(0, first, invert ? skip : via, invert ? via : skip);
            f.jump(second, join, {result(second, compare(second, reverse, form & 16))});
            const auto original = lower(m);
            CHECK(simplifyRanges(f));
            CHECK(f.blocks[0].end.kind == End::jump);
            vm::Machine before(original), after(finish(m));
            const Word bias = span.biased ? sign : 0;
            auto check = [&](Word v) {
                const bool in = (v ^ bias) >= (span.lo ^ bias) && (v ^ bias) <= (span.hi ^ bias);
                const Word expected = in != invert ? (normalize ? 1 : all) : 0;
                CHECK(execute(before, v) == expected && execute(after, v) == expected);
            };
            for (Word v : boundaries)
                check(v);
            for (Word v : {span.lo, span.hi}) {
                check(v - 1);
                check(v);
                check(v + 1);
            }
        }
    }
}

// A second test with observable work must remain short-circuited even
// when both comparisons are against the same SSA value.
void intervalEffects() {
    using enum Type;
    for (bool effect : {false, true}) {
        Module m;
        m.globals = {0};
        auto& f = m.functions.emplace_back("guarded", i64);
        Id x = f.parameter(0, i64), second = f.addBlock(), yes = f.addBlock(), no = f.addBlock();
        Id first = f.compute(0, Op::SLE, mask, {f.constant(0, 0), x});
        f.branch(0, first, {second}, {no});
        if (effect) {
            Id g = f.emit(second, {Kind::global, pointer, 1});
            f.emit(second, {Kind::store, unit, 0, {g, f.constant(second, 23)}});
        }
        Id last = f.compute(second, Op::SLE, mask, {f.constant(second, 8), x});
        f.branch(second, last, {no}, {yes});
        f.ret(no, f.constant(no, 0));
        f.ret(yes, f.constant(yes, 1));
        CHECK(simplifyRanges(f) != effect);
        vm::Machine machine(finish(m));
        CHECK(execute(machine, all) == 0 && machine.memory()[vm::globalBase] == 0);
        CHECK(execute(machine, 0) == 1 && machine.memory()[vm::globalBase] == (effect ? 23 : 0));
        CHECK(execute(machine, 7) == 1 && execute(machine, 8) == 0 && execute(machine, sign) == 0);
    }
}

void differential() {
    // Recheck signed/unsigned comparisons inside both dominated subtrees.
    // The generated translations deliberately cross 0 and the sign boundary.
    constexpr Op ops[]{Op::ADD, Op::SUB, Op::AND, Op::OR, Op::XOR, Op::SHL, Op::SHR, Op::SAR, Op::UREM};
    std::mt19937_64 rng(9834);
    auto value = [&] { return rng() % 3 ? boundaries[rng() % std::size(boundaries)] : rng(); };
    for (int test = 0; test < 256; ++test) {
        Module m;
        auto& f = m.functions.emplace_back("generated", Type::u64);
        Id x = f.parameter(0, Type::u64), yes = f.addBlock(), no = f.addBlock();
        Id bound = f.constant(0, value());
        Id guard = f.compute(0, comparisons[test % 6], Type::mask, {x, bound});
        f.branch(0, guard, {yes}, {no});
        for (Id b : {yes, no}) {
            Id result = f.constant(b, b, Type::u64), current = x;
            for (int i = 0; i < 20; ++i) {
                auto op = ops[rng() % std::size(ops)];
                auto rhs = value();
                if (op == Op::UREM) rhs |= 1;
                current = f.compute(b, op, Type::u64, {current, f.constant(b, rhs)});
                Id other = rng() % 3 ? f.constant(b, value()) : x;
                Id cmp = f.compute(b, comparisons[rng() % 6], Type::mask, {current, other});
                result = f.compute(b, Op::SUB, Type::u64,
                                   {f.compute(b, Op::ADD, Type::u64, {result, result}), cmp});
            }
            f.ret(b, result);
        }
        vm::Machine before(lower(m));
        simplifyRanges(f);
        vm::Machine after(finish(m));
        auto check = [&](Word input) { CHECK(execute(before, input) == execute(after, input)); };
        for (Word v : boundaries)
            check(v);
        for (int i = 0; i < 32; ++i)
            check(rng());
    }
}
} // namespace

int main() {
    addressChecks();
    fixedTrips();
    bounded();
    thresholds();
    scopes();
    loop();
    rawValues();
    effects();
    intervals();
    intervalEffects();
    differential();
    std::cout << "Integer range and branch checks passed\n";
}
