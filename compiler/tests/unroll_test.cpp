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

enum class Case {
    normal,
    dynamic,
    longLoop,
    infinity,
    expensive,
    uninitialized,
    raw,
    indirectWrite,
    escape,
    zero,
    unknown,
    conversion,
    external,
    host
};

Module loop(Case mode, unsigned count = 5, int products = 12) {
    Module m;
    m.globals = {9};
    auto& f = m.functions.emplace_back("sum", Type::u64);
    const unsigned n = mode == Case::longLoop ? 10 : count;
    f.locals = n;
    Id x = f.parameter(0, Type::u64), y = f.parameter(0, Type::u64);
    Id header = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    auto immediate = [&](Word k) { return f.constant(0, k, Type::u64); };
    auto load = [&](Id p) { return f.emit(body, {Kind::load, Type::u64, 0, {p}}); };
    auto store = [&](Id b, Id p, Id v) { f.emit(b, {Kind::store, Type::unit, 0, {p, v}}); };
    Id base = f.emit(0, {Kind::local, Type::pointer});
    Id alias = f.emit(0, {Kind::local, Type::pointer});
    Id state = f.emit(0, {Kind::global, Type::pointer, 1});
    for (unsigned j = 0; j < n; ++j) {
        if (mode == Case::uninitialized && j == 1) continue;
        Id p = f.compute(0, Op::ADD, Type::pointer, {base, immediate(j)});
        store(0, p, j % 2 ? x : y);
    }
    Id limit = mode == Case::dynamic ? x : immediate(n);
    Id one = immediate(1), two = immediate(2);
    Id raw = mode == Case::raw || mode == Case::indirectWrite ? f.parameter(0, Type::pointer) : none;
    Id i = f.parameter(header, Type::u64), a = f.parameter(header, Type::u64),
       b = f.parameter(header, Type::u64);
    Id sum = f.parameter(header, Type::u64);
    f.jump(0, header, {immediate(0), x, y, immediate(0)});
    Id test = f.compute(header, Op::ULT, Type::mask, {i, limit});
    f.branch(header, test, {body}, {done});
    Id p = f.compute(body, Op::ADD, Type::pointer, {base, i});
    Id q = f.compute(body, Op::ADD, Type::pointer, {alias, i});
    Id value = f.compute(body, Op::ADD, Type::u64, {load(p), a});
    store(body, q, value);
    Id updated = f.compute(body, Op::ADD, Type::u64, {load(state), load(p)});
    store(body, state, updated);
    if (mode == Case::escape) store(body, state, p);
    if (mode == Case::raw) load(raw);
    if (mode == Case::indirectWrite) store(body, raw, x);
    if (mode == Case::conversion) {
        Id bits = f.compute(body, Op::MOV, Type::f64, {x});
        updated = f.compute(body, Op::F2U, Type::u64, {bits});
    }
    if (mode == Case::host) {
        probes::emit(f, body, Type::unit, 0);
    }
    if (mode == Case::external) f.emit(body, {Kind::call, Type::unit, 1});
    if (mode == Case::zero || mode == Case::unknown) {
        Id d = mode == Case::zero ? f.compute(body, Op::SUB, Type::u64, {i, two}) : x;
        updated = f.compute(body, Op::UDIV, Type::u64, {updated, d});
    }
    if (mode == Case::expensive)
        for (int j = 0; j < products; ++j)
            updated = f.compute(body, Op::MUL, Type::u64, {updated, j % 2 ? updated : b});
    Id score = f.compute(body, Op::ADD, Type::u64, {sum, updated});
    Id next = f.compute(body, Op::ADD, Type::u64, {i, one});
    f.jump(body, header, {mode == Case::infinity ? i : next, b, a, score});
    f.ret(done, sum);
    if (mode == Case::external) m.functions.emplace_back("callee").ret(0);
    verify(m);
    return m;
}

void aliasesAndState() {
    auto m = loop(Case::normal);
    auto baseline = lower(m);
    auto reports = optimize(m, 2);
    verify(m);
    CHECK(std::ranges::any_of(reports, [](const auto& p) { return p.pass == "unroll"; }));
    CHECK(m.functions[0].blocks.size() == 1 && !m.functions[0].locals);
    auto optimized = lower(m);
    CHECK(optimized.code.size() < baseline.code.size());
    CHECK(optimized.functions[0].slots <= baseline.functions[0].slots);
    vm::Machine before(baseline), after(optimized);
    std::mt19937_64 rng(0x2026);
    Word state = 9;
    for (unsigned trial = 0; trial < 1024; ++trial) {
        Word x = rng(), y = rng(), sum = 0;
        for (unsigned i = 0; i < 5; ++i) {
            state += x + y;
            sum += state;
        }
        for (auto* vm : {&before, &after}) {
            vm->entryFrame()[1] = x;
            vm->entryFrame()[2] = y;
            CHECK(vm->execute());
            CHECK(vm->entryFrame()[0] == sum);
            CHECK(vm->memory()[adventure::vm::globalBase] == state);
        }
    }
}

void sameSize() {
    // A single compare-and-branch makes the loop one instruction smaller.
    // At 15 products the forms tie in size and the array can disappear.
    auto m = loop(Case::expensive, 2, 15);
    auto original = m;
    std::vector<PassReport> reports;
    unrollLocalLoops(m, reports);
    CHECK(reports.size() == 1 && reports[0].pass == "unroll");
    auto finish = [&](Module& source) {
        combine(source, reports);
        hoistInvariants(source.functions[0]);
        return lower(source);
    };
    const auto a = finish(original), b = finish(m);
    CHECK(a.code.size() == b.code.size() && a.functions[0].slots > b.functions[0].slots);
    // One more product would duplicate too much code.
    auto larger = loop(Case::expensive, 2, 16);
    reports.clear();
    unrollLocalLoops(larger, reports);
    CHECK(reports.empty());
    vm::Machine before(a), after(b);
    for (Word i = 0; i < 128; ++i) {
        for (auto* machine : {&before, &after}) {
            machine->entryFrame()[1] = i * 19;
            machine->entryFrame()[2] = Word(-3) - i;
        }
        const auto x = before.execute(), y = after.execute();
        CHECK(x && y && y.remaining > x.remaining);
        CHECK(before.entryFrame()[0] == after.entryFrame()[0] &&
              before.memory()[adventure::vm::globalBase] == after.memory()[adventure::vm::globalBase]);
    }
}

void unchanged() {
    using enum Case;
    for (auto mode : {dynamic, longLoop, infinity, expensive, uninitialized, raw, indirectWrite, escape, zero,
                      unknown, conversion, external, host}) {
        auto m = loop(mode);
        auto before = dump(m);
        std::vector<PassReport> reports;
        unrollLocalLoops(m, reports);
        verify(m);
        CHECK(reports.empty() && dump(m) == before);
    }
}

void indirectAlias() {
    auto m = loop(Case::indirectWrite);
    auto original = lower(m, false);
    optimize(m, 2);
    auto optimized = lower(m);
    for (const auto* p : {&original, &optimized}) {
        vm::Machine vm(*p);
        vm.entryFrame()[1] = 13;
        vm.entryFrame()[2] = 5;
        vm.entryFrame()[3] = vm::globalBase; // The unknown destination aliases the direct global.
        CHECK(vm.execute());
        CHECK(vm.memory()[adventure::vm::globalBase] == 13);
        CHECK(vm.entryFrame()[0] == 27 + 4 * 31);
    }
}

void faults() {
    using enum vm::Fault;
    for (auto [mode, fault] : {std::pair{Case::zero, divideByZero},
                               {Case::unknown, divideByZero},
                               {Case::raw, address},
                               {Case::indirectWrite, address},
                               {Case::conversion, conversion}}) {
        auto m = loop(mode);
        auto original = lower(m, false);
        optimize(m, 2);
        auto optimized = lower(m);
        for (const auto* p : {&original, &optimized}) {
            vm::Machine vm(*p);
            const Word x = mode == Case::conversion ? 0x7ff0000000000000ULL : 0;
            vm.entryFrame()[1] = x;
            vm.entryFrame()[2] = 11;
            if (mode == Case::raw || mode == Case::indirectWrite) vm.entryFrame()[3] = 0;
            CHECK(vm.execute().fault == fault);
            // The store on the failing iteration also commits.
            CHECK(vm.memory()[adventure::vm::globalBase] == (mode == Case::zero ? 42u : x + 20u));
        }
    }
}

// The loop arguments swap on each backedge. Resolving them in sequence
// during cloning would replace both lanes by the same value.
enum class Phase {
    ascending,
    descending,
    wrap,
    odd,
    single,
    empty,
    dynamic,
    wrongBlock,
    longLoop,
    nonterminating,
    expensive,
    exitEarly,
    divide,
    store
};

Module phases(Phase mode) {
    Module m;
    auto& f = m.functions.emplace_back("rotate", Type::u64);
    Id x = f.parameter(0, Type::u64), y = f.parameter(0, Type::u64);
    Id head = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    auto literal = [&](Word value) { return f.constant(0, value, Type::u64); };
    const bool down = mode == Phase::descending;
    Id zero = literal(0), one = literal(1);
    Id start = zero, stop = literal(8);
    switch (mode) {
    case Phase::descending:
        std::swap(start, stop);
        break;
    case Phase::empty:
        stop = zero;
        break;
    case Phase::dynamic:
        stop = x;
        break;
    case Phase::odd:
        stop = literal(7);
        break;
    case Phase::single:
        stop = one;
        break;
    case Phase::longLoop:
        stop = literal(66);
        break;
    case Phase::wrap:
        start = literal(Word(-4));
        stop = literal(4);
        break;
    default:
        break;
    }
    Id i = f.parameter(head, Type::u64), a = f.parameter(head, Type::u64);
    Id b = f.parameter(head, Type::u64), sum = f.parameter(head, Type::u64);
    f.jump(0, head, {start, x, y, zero});
    // x and i both have parameter index 0 in their respective blocks.
    Id test = down ? f.compute(head, Op::EQ, Type::mask, {stop, i})
                   : f.compute(head, Op::NE, Type::mask, {mode == Phase::wrongBlock ? x : i, stop});
    f.branch(head, test, {down ? done : body}, {down ? body : done});
    Id delta = mode == Phase::nonterminating ? zero : one;
    Id next = down ? f.compute(body, Op::SUB, Type::u64, {i, delta})
                   : f.compute(body, Op::ADD, Type::u64, {delta, i});
    Id value = f.compute(body, Op::ADD, Type::u64, {a, i});
    if (mode == Phase::divide) {
        Id divisor = f.compute(body, Op::SUB, Type::u64, {i, one});
        f.compute(body, Op::UDIV, Type::u64, {a, divisor}); // unused, faults on the second trip
    }
    if (mode == Phase::store) {
        m.globals.push_back(0);
        Id p = f.emit(body, {Kind::global, Type::pointer, 1});
        f.emit(body, {Kind::store, Type::unit, 0, {p, a}});
    }
    Id total = f.compute(body, Op::ADD, Type::u64, {sum, value});
    if (mode == Phase::expensive)
        for (unsigned n = 0; n < 12; ++n)
            total = f.compute(body, Op::MUL, Type::u64, {total, total});
    if (mode == Phase::exitEarly)
        f.branch(body, a, {head, {next, b, a, total}}, {done});
    else
        f.jump(body, head, {next, b, a, total});
    f.ret(done, f.compute(done, Op::SUB, Type::u64, {sum, a}));
    verify(m);
    return m;
}

void paired() {
    std::mt19937_64 rng(519247);
    for (auto mode : {Phase::ascending, Phase::descending, Phase::wrap, Phase::odd}) {
        auto m = phases(mode);
        auto original = lower(m, false);
        auto before = m;
        std::vector<PassReport> reports;
        unrollLocalLoops(m, reports);
        verify(m);
        CHECK(reports.size() == 1 && reports[0].pass == "unroll-pair");
        auto finish = [&](Module& source) {
            combine(source, reports);
            hoistInvariants(source.functions[0]);
            return lower(source);
        };
        const auto plain = finish(before), optimized = finish(m);
        CHECK(optimized.code.size() <= plain.code.size());
        CHECK(optimized.functions[0].slots <= plain.functions[0].slots);
        vm::Machine raw(original), ref(plain), fast(optimized);
        for (unsigned trial = 0; trial < 256; ++trial) {
            Word x = rng(), y = rng();
            auto cost = [&](vm::Machine& machine) {
                machine.entryFrame()[1] = x;
                machine.entryFrame()[2] = y;
                auto result = machine.execute();
                CHECK(result);
                return vm::Options{}.budget - result.remaining;
            };
            cost(raw);
            CHECK(cost(fast) < cost(ref));
            CHECK(fast.entryFrame()[0] == raw.entryFrame()[0]);
            CHECK(ref.entryFrame()[0] == raw.entryFrame()[0]);
        }
    }
    for (auto mode :
         {Phase::single, Phase::empty, Phase::dynamic, Phase::wrongBlock, Phase::longLoop,
          Phase::nonterminating, Phase::expensive, Phase::exitEarly, Phase::divide, Phase::store}) {
        auto m = phases(mode);
        auto before = dump(m);
        std::vector<PassReport> reports;
        unrollLocalLoops(m, reports);
        verify(m);
        CHECK(reports.empty() && dump(m) == before);
        if (mode == Phase::divide || mode == Phase::store) {
            optimize(m, 2);
            auto program = lower(m);
            vm::Machine machine(program);
            machine.entryFrame()[1] = 11;
            machine.entryFrame()[2] = 17;
            auto result = machine.execute();
            if (mode == Phase::divide)
                CHECK(result.fault == vm::Fault::divideByZero);
            else
                CHECK(result && machine.memory()[adventure::vm::globalBase] == 17);
        }
    }
}

} // namespace

int main() {
    aliasesAndState();
    sameSize();
    unchanged();
    indirectAlias();
    faults();
    paired();
    std::cout << "Bounded array unroll checks passed\n";
}
