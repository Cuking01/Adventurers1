#include "advcc/optimize.hpp"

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
            CHECK(machine.memory()[1] == v && machine.entryFrame()[4] == 17);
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
    for (auto* program : {&before, &after}) {
        vm::Machine machine(*program);
        for (Word value : {0x8000000000000000ull, 0x7ff800000000abcdull, 0x7ff0000000000001ull}) {
            machine.entryFrame()[1] = value;
            CHECK(machine.execute() && machine.entryFrame()[0] == value);
            CHECK(machine.memory()[1] == 9);
        }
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
        CHECK(machine.memory()[1] == 42);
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
        machine.entryFrame()[1] = 1; // aliases the direct global
        CHECK(machine.execute() && machine.entryFrame()[0] == (write ? 83 : 42));
        CHECK(machine.memory()[1] == 17);
        machine.entryFrame()[1] = 0; // trap before the final store
        CHECK(machine.execute().fault == vm::Fault::address && machine.memory()[1] == 42);
    }
}

Module generate(std::mt19937_64& rng) {
    Module m;
    m.globals = {rng(), rng(), rng()};
    m.systems.push_back({"observe", {Type::u64}, Type::u64});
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
            acc = f.emit(0, {Kind::system, Type::u64, 0, {acc}});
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
        return {mem[1], mem[2], mem[3], frame[4], frame[5]};
    }

    vm::SystemCall binding() {
        return {1, 1, 5, [this](auto input, auto output) {
                    auto values = snapshot();
                    calls.emplace_back(values, input[0]);
                    output[0] = input[0] ^ values[0] ^ values[4];
                    return !reject;
                }};
    }
};

void differential() {
    std::mt19937_64 rng(5427);
    for (int i = 0; i < 128; ++i) {
        Module m = generate(rng);
        Observer a, b;
        vm::Machine before(lower(m), {}, {a.binding()}), after(optimized(m), {}, {b.binding()});
        a.machine = &before;
        b.machine = &after;
        // The entry frame starts at absolute address 4. Addresses 8/9 alias
        // local cells, 1/2/3 alias globals, zero and one-past can fault.
        // Reject the last run's first SYS, observing the state before failure.
        constexpr std::array<Word, 8> addresses{1, 2, 3, 8, 9, 0, vm::Options{}.words, 1};
        for (std::size_t j = 0; j < addresses.size(); ++j) {
            before.entryFrame()[1] = after.entryFrame()[1] = rng();
            before.entryFrame()[2] = after.entryFrame()[2] = rng();
            before.entryFrame()[3] = after.entryFrame()[3] = addresses[j];
            a.reject = b.reject = (j + 1 == addresses.size());
            a.calls.clear();
            b.calls.clear();
            auto left = before.execute(), right = after.execute();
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
    barriers();
    unknownAddresses();
    differential();
    std::cout << "Basic-block memory optimization checks passed\n";
}
