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
        m.systems.push_back({"notify", {}, Type::unit});
        f.emit(body, {Kind::system, Type::unit});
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
            CHECK(vm->memory()[1] == state);
        }
    }
}

void sameSize() {
    // The backend can skip the first guard. The straight-line form now
    // ties the original code size but removes both the array and loop.
    auto m = loop(Case::expensive, 2, 16);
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
    CHECK(a.code.size() >= b.code.size() && a.functions[0].slots > b.functions[0].slots);
    vm::Machine before(a), after(b);
    for (Word i = 0; i < 128; ++i) {
        for (auto* machine : {&before, &after}) {
            machine->entryFrame()[1] = i * 19;
            machine->entryFrame()[2] = Word(-3) - i;
        }
        const auto x = before.execute(), y = after.execute();
        CHECK(x && y && y.remaining > x.remaining);
        CHECK(before.entryFrame()[0] == after.entryFrame()[0] && before.memory()[1] == after.memory()[1]);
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
        vm.entryFrame()[3] = 1; // The unknown destination aliases the direct global.
        CHECK(vm.execute());
        CHECK(vm.memory()[1] == 13);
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
            CHECK(vm.memory()[1] == (mode == Case::zero ? 42u : x + 20u));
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
    std::cout << "Bounded array unroll checks passed\n";
}
