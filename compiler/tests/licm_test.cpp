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
bool contains(const Function& f, Id b, Id id) {
    const auto& code = f.blocks[b].code;
    return std::ranges::find(code, id) != code.end();
}

vm::Program optimized(Module& m, bool expected = true) {
    verify(m);
    CHECK(hoistInvariants(m.functions[0]) == expected);
    verify(m);
    return lower(m);
}

void nestedLoops() {
    Module m;
    auto& f = m.functions.emplace_back("nested", Type::u64);
    Id outer = f.addBlock(), pre = f.addBlock(), inner = f.addBlock();
    Id body = f.addBlock(), latch = f.addBlock(), done = f.addBlock();
    Id x = f.parameter(0, Type::u64), count = f.parameter(0, Type::u64);
    Id zero = f.constant(0, 0, Type::u64);
    f.jump(0, outer, {zero, zero});
    Id i = f.parameter(outer, Type::u64), sum = f.parameter(outer, Type::u64);
    f.branch(outer, f.compute(outer, Op::ULT, Type::mask, {i, count}), {pre}, {done});
    f.jump(pre, inner, {zero, sum});
    Id j = f.parameter(inner, Type::u64), acc = f.parameter(inner, Type::u64);
    Id more = f.compute(inner, Op::ULT, Type::mask, {j, f.constant(inner, 4)});
    f.branch(inner, more, {body}, {latch});
    Id factor = f.constant(body, 37);
    Id scale = f.compute(body, Op::MUL, Type::u64, {x, factor});
    Id bias = f.compute(body, Op::ADD, Type::u64, {scale, i});
    Id next = f.compute(body, Op::IADD3, Type::u64, {acc, bias, j});
    Id inc = f.compute(body, Op::ADD, Type::u64, {j, f.constant(body, 1)});
    f.jump(body, inner, {inc, next});
    Id step = f.compute(latch, Op::ADD, Type::u64, {i, f.constant(latch, 1)});
    f.jump(latch, outer, {step, acc});
    f.ret(done, sum);

    vm::Machine before(lower(m)), after(optimized(m));
    CHECK(contains(f, 0, factor) && contains(f, 0, scale));
    CHECK(contains(f, pre, bias) && contains(f, body, next));
    CHECK(!hoistInvariants(f));
    std::mt19937_64 rng(7654);
    for (Word n = 0; n < 32; ++n) {
        Word input = rng();
        before.entryFrame()[1] = after.entryFrame()[1] = input;
        before.entryFrame()[2] = after.entryFrame()[2] = n;
        auto a = before.execute(), b = after.execute();
        CHECK(a && b);
        if (n) CHECK(b.remaining > a.remaining);
        // Sum of (37*x + i + j) for 0 <= i < n and 0 <= j < 4.
        Word expected = n * (148 * input + 6) + 2 * n * (n - 1);
        CHECK(before.entryFrame()[0] == expected && after.entryFrame()[0] == expected);
    }
}

void mutableMemory() {
    Module m;
    m.globals = {0, 7};
    auto& f = m.functions.emplace_back("memory", Type::u64);
    f.locals = 2;
    Id header = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    Id count = f.parameter(0, Type::u64), result = f.emit(0, {Kind::local, Type::pointer, 1});
    f.emit(0, {Kind::store, Type::unit, 0, {result, f.constant(0, 0)}});
    f.jump(0, header, {count});
    Id left = f.parameter(header, Type::u64);
    f.branch(header, left, {body}, {done});
    Id one = f.constant(body, 1);
    Id base = f.emit(body, {Kind::local, Type::pointer, 0});
    Id p = f.compute(body, Op::ADD, Type::pointer, {base, one});
    Id global = f.emit(body, {Kind::global, Type::pointer, 1});
    Id q = f.compute(body, Op::ADD, Type::pointer, {global, one});
    Id x = f.emit(body, {Kind::load, Type::u64, 0, {p}});
    Id y = f.emit(body, {Kind::load, Type::u64, 0, {q}});
    Id tick = probes::emit(f, body, Type::u64, 0);
    Id sum = f.compute(body, Op::ADD, Type::u64, {x, y});
    Id next = f.compute(body, Op::ADD, Type::u64, {y, tick});
    f.emit(body, {Kind::store, Type::unit, 0, {p, sum}});
    f.emit(body, {Kind::store, Type::unit, 0, {q, next}});
    f.jump(body, header, {f.compute(body, Op::SUB, Type::u64, {left, one})});
    f.ret(done, f.emit(done, {Kind::load, Type::u64, 0, {result}}));
    auto original = lower(m), moved = optimized(m);
    CHECK(contains(f, 0, p) && contains(f, 0, q));
    for (Id id : {x, y, tick, sum, next})
        CHECK(contains(f, body, id));
    for (auto program : {&original, &moved}) {
        for (Word n : {0, 1, 25}) {
            Word calls = 0;
            vm::SystemCall binding = probes::handler(0, 3, [&](auto, auto out) {
                out[0] = ++calls;
                return true;
            });
            vm::Machine vm(*program, {}, {binding});
            vm.entryFrame()[1] = n;
            CHECK(vm.execute() && calls == n);
            CHECK(vm.memory()[adventure::vm::globalBase + 1] == 7 + n * (n + 1) / 2);
            CHECK(vm.entryFrame()[0] == n * 7 + (n + 1) * n * (n - 1) / 6);
        }
    }
}

void conditionalFaults() {
    using enum Op;
    using vm::Fault;
    struct Case {
        Kind kind;
        Op op = NOP;
    };
    constexpr Case cases[]{{Kind::compute, UDIV}, {Kind::compute, SDIV}, {Kind::compute, UREM},
                           {Kind::compute, SREM}, {Kind::compute, FDIV}, {Kind::compute, F2I},
                           {Kind::compute, F2U},  {Kind::load},          {Kind::call},
                           {Kind::callIndirect}};
    for (auto [kind, op] : cases) {
        Module m;
        auto& f = m.functions.emplace_back("guarded", Type::u64);
        Id header = f.addBlock(), body = f.addBlock(), done = f.addBlock();
        Id count = f.parameter(0, Type::u64);
        f.jump(0, header, {count});
        Id left = f.parameter(header, Type::u64);
        f.branch(header, left, {body}, {done});
        Id zero = f.constant(body, 0, Type::u64);
        Id safe = f.compute(body, Op::ADD, Type::u64, {count, f.constant(body, 1)});
        Id guarded;
        Fault expected;
        if (kind == Kind::load || kind == Kind::callIndirect) {
            Id null = f.constant(body, 0, Type::pointer);
            guarded = f.emit(body, {kind, Type::u64, 0, {null}});
            expected = kind == Kind::load ? Fault::address : Fault::functionPointer;
        } else if (kind == Kind::call) {
            guarded = f.emit(body, {Kind::call, Type::unit, 1});
            expected = Fault::trap;
        } else if (op == F2I || op == F2U) {
            Id inf = f.constant(body, 0x7ff0000000000000ull, Type::f64);
            guarded = f.compute(body, op, op == F2I ? Type::i64 : Type::u64, {inf});
            expected = Fault::conversion;
        } else {
            guarded = f.compute(body, op, op == FDIV ? Type::f64 : Type::u64, {safe, zero});
            expected = op == FDIV ? Fault::none : Fault::divideByZero;
        }
        f.jump(body, header, {zero});
        f.ret(done, count);
        auto& callee = m.functions.emplace_back("trap");
        callee.blocks[0].end = {End::trap, callee.constant(0, 7)};
        vm::Machine before(lower(m)), after(optimized(m));
        CHECK(contains(m.functions[0], body, guarded) && contains(m.functions[0], 0, safe));
        for (auto* machine : {&before, &after}) {
            machine->entryFrame()[1] = 0;
            CHECK(machine->execute() && !machine->entryFrame()[0]);
            machine->entryFrame()[1] = 1;
            CHECK(machine->execute().fault == expected);
        }
    }
}

void noncanonical() {
    Module m;
    auto& f = m.functions.emplace_back("optional");
    Id header = f.addBlock(), side = f.addBlock(), latch = f.addBlock(), done = f.addBlock();
    Id x = f.parameter(0, Type::u64);
    f.jump(0, header);
    f.branch(header, x, {side}, {latch});
    f.compute(side, Op::MUL, Type::u64, {x, x});
    f.jump(side, latch);
    f.branch(latch, x, {header}, {done});
    f.ret(done);
    optimized(m, false); // side does not dominate the latch
    auto& entry = f.blocks[0].end;
    entry = {End::branch, x, {header}, {done}};
    std::swap(f.blocks[side].code, f.blocks[latch].code);
    optimized(m, false); // no dedicated preheader
    entry.no = {side};
    optimized(m, false); // two independent entries into the cycle
}

void pressure() {
    Module m;
    auto& f = m.functions.emplace_back("self", Type::u64);
    Id loop = f.addBlock(), done = f.addBlock();
    Id input = f.parameter(0, Type::u64);
    f.jump(0, loop, {f.constant(0, 3, Type::u64), f.constant(0, 0, Type::u64)});
    Id left = f.parameter(loop, Type::u64), sum = f.parameter(loop, Type::u64);
    for (Word i = 1; i <= 256; ++i) {
        Id product = f.compute(loop, Op::MUL, Type::u64, {input, f.constant(loop, i)});
        sum = f.compute(loop, Op::ADD, Type::u64, {sum, product});
    }
    Id next = f.compute(loop, Op::SUB, Type::u64, {left, f.constant(loop, 1)});
    f.branch(loop, next, {loop, {next, sum}}, {done});
    f.ret(done, sum);
    auto before = lower(m), after = optimized(m);
    CHECK(after.functions[0].slots <= before.functions[0].slots + 6);
    vm::Machine vm(after);
    vm.entryFrame()[1] = 17;
    CHECK(vm.execute() && vm.entryFrame()[0] == 17 * 3 * 128 * 257);
}

// The body has an optional single use of i in addition to ++i. Address
// arithmetic is deliberately observed as raw words here, including wrap.
struct Counted {
    Module m;
    Id head, body, exit, i, sum, test, next, derived = none;

    Counted(Op op, Word count, Word factor, Op cmp = Op::ULT, bool guarded = false, Word start = 0,
            Op stop = Op::NOP) {
        auto& f = m.functions.emplace_back("counted", Type::u64);
        head = f.addBlock();
        body = f.addBlock();
        exit = f.addBlock();
        const auto type = cmp == Op::SLT ? Type::i64 : Type::u64;
        Id seed = f.parameter(0, Type::u64), base = f.parameter(0, Type::pointer);
        Id init = f.constant(0, start, type);
        if (guarded) {
            Id skip = f.addBlock(), flag = f.parameter(0, Type::u64);
            f.branch(0, flag, {skip}, {head, {init, seed}});
            f.ret(skip, seed);
        } else {
            f.jump(0, head, {init, seed});
        }
        i = f.parameter(head, type);
        sum = f.parameter(head, Type::u64);
        test = f.compute(head, cmp, Type::mask, {i, f.constant(head, count, type)});
        f.branch(head, test, {body}, {exit});
        Id k = f.constant(body, factor, type);
        switch (op) {
        case Op::MUL:
            derived = f.compute(body, op, type, {k, i});
            break;
        case Op::SHL:
            derived = f.compute(body, op, type, {i, k});
            break;
        case Op::ADD:
            derived = f.compute(body, op, Type::pointer, {base, i});
            break;
        case Op::IMAD:
            derived = f.compute(body, op, Type::pointer, {i, k, base});
            break;
        default:
            break;
        }
        Id value = f.compute(body, Op::IMAD, Type::u64,
                             {sum, f.constant(body, 31), derived == none ? seed : derived});
        Id latch = body;
        if (stop != Op::NOP) {
            latch = f.addBlock();
            Id terminal = f.parameter(0, f.nodes[derived].type);
            Id decision = f.compute(body, stop, Type::mask, {derived, terminal});
            f.branch(body, decision, {stop == Op::EQ ? exit : latch}, {stop == Op::EQ ? latch : exit});
        }
        next = f.compute(latch, Op::ADD, type, {f.constant(latch, 1), i});
        f.jump(latch, head, {next, value});
        f.ret(exit, sum);
    }
};

void counters() {
    using enum Op;
    struct Case {
        Op op;
        Word n, factor;
        bool guarded;
    };
    constexpr Case cases[]{{NOP, 1, 0, false}, {NOP, 33, 0, true},   {MUL, 6, ~Word{0} / 6, false},
                           {MUL, 16, 3, true}, {SHL, 13, 67, false}, {ADD, 8, 1, false},
                           {IMAD, 5, 3, false}};
    std::mt19937_64 rng(430);
    for (auto [op, n, factor, guarded] : cases) {
        for (auto cmp : {ULT, SLT}) {
            Counted c(op, n, factor, cmp, guarded);
            const auto a = lower(c.m), b = optimized(c.m);
            auto& f = c.m.functions[0];
            CHECK(!hoistInvariants(f));
            CHECK(b.code.size() <= a.code.size());
            if (op == NOP)
                CHECK(f.blocks[c.head].end.value == c.i && f.nodes[c.next].op == SUB);
            else
                CHECK(f.blocks[c.head].parameters[0] == c.derived && f.nodes[c.test].op == NE);
            vm::Machine before(a), after(b);
            for (unsigned t = 0; t < 32; ++t) {
                Word seed = rng(), base = t ? rng() : ~Word{2};
                const bool skip = guarded && (t & 1);
                for (auto* machine : {&before, &after}) {
                    machine->entryFrame()[1] = seed;
                    machine->entryFrame()[2] = base;
                    if (guarded) machine->entryFrame()[3] = skip;
                }
                auto x = before.execute(), y = after.execute();
                CHECK(x && y);
                CHECK(y.remaining >= x.remaining);
                if (!skip && op == NOP) {
                    // A fused JULT/JSLT already costs the same as JNZ.
                    // Bound the optimized loop independently so a missed
                    // fusion on both sides cannot mask a regression.
                    CHECK(vm::Options{}.budget - y.remaining <= 3 * n + 4 + guarded);
                }
                if (!skip && op != NOP) CHECK(y.remaining > x.remaining);
                Word expected = seed;
                for (Word i = 0; !skip && i < n; ++i) {
                    Word offset = op == SHL ? i << (factor & 63) : i * factor;
                    Word val = op == NOP ? seed : (op == ADD || op == IMAD ? base + offset : offset);
                    expected = expected * 31 + val;
                }
                CHECK(before.entryFrame()[0] == expected && after.entryFrame()[0] == expected);
            }
        }
    }
}

void sliceCounters() {
    using enum Op;
    constexpr Word top = ~Word{0};
    for (Op cmp : {ULT, SLT}) {
        for (Op op : {MUL, SHL, IMAD, ADD}) {
            for (Op stop : {NOP, EQ, NE}) {
                // The index and base can start near the word limit. The
                // scaled interval wraps, but its length still fits one cell.
                const Word start = cmp == ULT ? top - 17 : (top >> 1) - 17;
                const Word factor = op == SHL ? 67 : op == ADD ? 1 : top / 16;
                const Word stride = op == SHL ? 8 : factor;
                Counted c(op, start + 16, factor, cmp, false, start, stop);
                vm::Machine before(lower(c.m)), after(optimized(c.m));
                CHECK(!hoistInvariants(c.m.functions[0]));
                for (Word length = stop == NOP ? 16 : 0; length <= 16; ++length) {
                    Word base = op == IMAD || op == ADD ? top - 5 : 0;
                    Word expected = 37;
                    for (Word k = 0; k < length; ++k)
                        expected = 31 * expected + base + (k + start) * stride;
                    for (auto* m : {&before, &after}) {
                        m->entryFrame()[1] = 37;
                        m->entryFrame()[2] = base;
                        if (stop != NOP) m->entryFrame()[3] = base + (length + start) * stride;
                    }
                    const auto old = before.execute(), now = after.execute();
                    CHECK(old && now);
                    CHECK(before.entryFrame()[0] == expected && after.entryFrame()[0] == expected);
                    if (length == 16) CHECK(now.remaining > old.remaining);
                }
            }
        }
    }
}

void skippedCounters() {
    auto skip = [](Counted c) { optimized(c.m, false); };
    using enum Op;
    skip(Counted(NOP, 0, 0));
    skip(Counted(NOP, ~Word{0}, 0, SLT));
    skip(Counted(MUL, 6, ~Word{0} / 6 + 1));
    skip(Counted(SHL, 2, 63));
    skip(Counted(IMAD, 8, 0));
    skip(Counted(ADD, 2, 1));
    skip(Counted(ADD, 4, 1, ULT, false, 4, EQ));
    skip(Counted(ADD, 4, 1, SLT, false, ~Word{0}, NE));
    skip(Counted(MUL, 34, Word{1} << 63, ULT, false, 32, EQ));
    Counted visible(ADD, 50, 1, ULT, false, 4, NE);
    visible.m.functions[0].blocks[visible.exit].end.value = visible.i;
    optimized(visible.m, false);
    skip(Counted(IMAD, 12, 3, ULT, true));
    for (int variant = 0; variant < 5; ++variant) {
        Counted c(NOP, 8, 0);
        auto& f = c.m.functions[0];
        auto& back = f.blocks[c.body].end.yes.arguments;
        // Observe i after the loop, or expose one of the three control
        // values through a second backedge argument.
        if (variant == 0) f.blocks[c.exit].end.value = c.i;
        if (variant == 1) back[1] = c.i;
        if (variant == 2) back[1] = c.next;
        if (variant == 3) {
            f.nodes[c.test].type = Type::u64;
            back[1] = c.test;
        }
        if (variant == 4) f.nodes[f.nodes[c.next].inputs[0]].data = 2;
        optimized(c.m, false);
    }
}

struct Masked {
    Module m;
    Id head, guard, body, latch, done;
    Id i, sum, condition, shift, bit, recorded, step;

    Masked(Word count, Op op, bool useIndex = true, bool signedIndex = false) {
        using enum Type;
        m.globals = {13};
        auto& f = m.functions.emplace_back("mask", u64);
        head = f.addBlock();
        guard = f.addBlock();
        body = f.addBlock();
        latch = f.addBlock();
        done = f.addBlock();
        const auto type = signedIndex ? i64 : u64;
        const Id input = f.parameter(0, u64), divisor = f.parameter(0, u64);
        const Id address = f.emit(0, {Kind::global, pointer, 1});
        Id zero = f.constant(0, 0, type), one = f.constant(0, 1, u64);
        f.jump(0, head, {zero, one});
        i = f.parameter(head, type);
        sum = f.parameter(head, u64);
        condition =
            f.compute(head, signedIndex ? Op::SLT : Op::ULT, mask, {i, f.constant(head, count, type)});
        f.branch(head, condition, {guard}, {done});
        shift = f.compute(guard, op, u64, {op == Op::SHL ? one : input, i});
        bit = f.compute(guard, Op::AND, u64, {op == Op::SHL ? input : one, shift});
        f.branch(guard, bit, {body}, {latch, {sum}});
        recorded = f.compute(body, Op::IMAD, u64, {sum, f.constant(body, 17), useIndex ? i : one});
        f.emit(body, {Kind::store, unit, 0, {address, recorded}});
        Id tick = probes::emit(f, body, u64, 0, {recorded});
        f.jump(body, latch, {f.compute(body, Op::UDIV, u64, {tick, divisor})});
        Id result = f.parameter(latch, u64);
        step = f.compute(latch, Op::ADD, type, {i, f.constant(latch, 1, type)});
        f.jump(latch, head, {step, result});
        f.ret(done, sum);
    }
};

void checkMaskLoop(Word n, Op op, bool indexed, bool sign, std::mt19937_64& rng) {
    Masked c(n, op, indexed, sign);
    const auto before = lower(c.m), after = optimized(c.m);
    auto& f = c.m.functions[0];
    CHECK(!hoistInvariants(f));
    CHECK(f.blocks[c.head].parameters.size() == (indexed ? 3u : 2u));
    if (indexed && n == 64) CHECK(f.blocks[0].end.yes.arguments.back() == f.blocks[0].parameters.front());
    CHECK(f.nodes[c.step].op == (indexed ? Op::ADD : Op::SHR));
    Word oldCost = 0, newCost = 0;
    for (int t = 0; t < 32; ++t) {
        constexpr Word edges[]{0, 1, ~Word{}, Word{1} << 63};
        const Word bits = t < 4 ? edges[t] : rng(), divisor = t % 5 != 1;
        std::vector<Word> expected;
        Word sum = 1;
        for (Word i = 0; i < n; ++i)
            if ((bits >> i) & 1) {
                sum = sum * 17 + (indexed ? i : 1);
                expected.push_back(sum);
                if (!divisor) break;
            }
        for (const auto* p : {&before, &after}) {
            std::vector<Word> calls;
            vm::SystemCall binding = probes::handler(1, 3, [&](auto in, auto out) {
                calls.push_back(in[0]);
                out[0] = in[0];
                return true;
            });
            vm::Machine machine(*p, {}, {binding});
            auto frame = machine.entryFrame();
            frame[1] = bits;
            frame[2] = divisor;
            const auto result = machine.execute();
            CHECK(calls == expected &&
                  machine.memory()[adventure::vm::globalBase] == (calls.empty() ? 13 : sum));
            if (divisor || calls.empty()) {
                CHECK(result && frame[0] == sum);
                (p == &before ? oldCost : newCost) += vm::Options{}.budget - result.remaining;
            } else
                CHECK(result.fault == vm::Fault::divideByZero);
        }
    }
    CHECK(newCost < oldCost);
}

void maskLoops() {
    std::mt19937_64 rng(809);
    for (Word n : {4, 5, 31, 63, 64})
        for (Op op : {Op::SHL, Op::SHR})
            for (bool indexed : {false, true})
                for (bool sign : {false, true})
                    checkMaskLoop(n, op, indexed, sign, rng);
}

void retainedMaskLoops() {
    for (Word n : {0, 3, 65}) {
        Masked c(n, Op::SHL);
        optimized(c.m, false);
    }
    for (int reason = 0; reason < 10; ++reason) {
        Masked c(5, Op::SHL);
        auto& f = c.m.functions[0];
        // Counter escape, a loop-carried mask, or an inactive edge
        // changing state all make the shortened loop invalid.
        if (reason == 0) f.blocks[c.done].end.value = c.i;
        if (reason == 1) f.nodes[c.bit].inputs[0] = c.sum;
        if (reason == 2) f.blocks[c.guard].end.no.arguments[0] = c.i;
        if (reason == 3) f.nodes[f.nodes[c.step].inputs[1]].data = 2;
        if (reason == 4) f.nodes[f.blocks[0].end.yes.arguments[0]].data = 1;
        if (reason == 5) f.nodes[c.recorded].inputs[2] = c.condition;
        if (reason == 6) f.nodes[c.recorded].inputs[2] = c.shift;
        if (reason == 7) f.nodes[c.recorded].inputs[2] = c.bit;
        if (reason == 8) f.nodes[c.shift].op = Op::SAR;
        if (reason == 9) {
            auto& block = f.blocks[c.latch];
            auto end = std::exchange(block.end, {});
            f.compute(c.latch, Op::UDIV, Type::u64, {c.sum, c.i});
            block.end = std::move(end);
        }
        optimized(c.m, false);
    }
}

void counterFaults() {
    Module m;
    m.globals = {10, 20, 0, 40, 50};
    auto& f = m.functions.emplace_back("partial");
    Id head = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    Id base = f.parameter(0, Type::pointer);
    f.jump(0, head, {f.constant(0, 0)});
    Id i = f.parameter(head, Type::i64);
    f.branch(head, f.compute(head, Op::SLT, Type::mask, {i, f.constant(head, 5)}), {body}, {done});
    Id addr = f.compute(body, Op::ADD, Type::pointer, {base, i});
    Id value = f.emit(body, {Kind::load, Type::u64, 0, {addr}});
    Id tick = probes::emit(f, body, Type::u64, 0);
    Id ratio = f.compute(body, Op::UDIV, Type::u64, {f.constant(body, 100), value});
    Id result = f.compute(body, Op::ADD, Type::u64, {ratio, tick});
    f.emit(body, {Kind::store, Type::unit, 0, {addr, result}});
    f.jump(body, head, {f.compute(body, Op::ADD, Type::i64, {i, f.constant(body, 1)})});
    f.ret(done);

    auto a = lower(m), b = optimized(m);
    CHECK(f.blocks[head].parameters[0] == addr);
    for (const auto* p : {&a, &b}) {
        for (Word arg : {0, 1}) {
            Word calls = 0;
            vm::SystemCall binding = probes::handler(0, 3, [&](auto, auto out) {
                out[0] = ++calls;
                return true;
            });
            vm::Machine machine(*p, {}, {binding});
            machine.entryFrame()[0] = arg ? vm::globalBase : 0;
            CHECK(machine.execute().fault == (arg ? vm::Fault::divideByZero : vm::Fault::address));
            CHECK(calls == (arg ? 3u : 0u));
            auto memory = machine.memory().subspan(vm::globalBase - 1);
            CHECK(memory[1] == (arg ? 11u : 10u) && memory[2] == (arg ? 7u : 20u));
            CHECK(memory[3] == 0 && memory[4] == 40 && memory[5] == 50);
        }
    }
}

} // namespace

int main() {
    nestedLoops();
    mutableMemory();
    conditionalFaults();
    noncanonical();
    pressure();
    counters();
    sliceCounters();
    skippedCounters();
    maskLoops();
    retainedMaskLoops();
    counterFaults();
    std::cout << "Loop invariant code motion checks passed\n";
}
