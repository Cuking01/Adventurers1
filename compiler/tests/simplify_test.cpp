#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "opcodes.hpp"
#include "sys_probe.hpp"

#include <algorithm>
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
Word run(const vm::Program& p, std::vector<Word> arguments = {}, vm::Fault fault = vm::Fault::none) {
    vm::Machine machine(p);
    auto frame = machine.entryFrame();
    CHECK(frame.size() >= arguments.size() + 1);
    std::copy(arguments.begin(), arguments.end(), frame.begin() + 1);
    CHECK(machine.execute().fault == fault);
    return frame[0];
}

void simplifyChecked(Module& m) {
    verify(m);
    std::vector<PassReport> reports;
    simplify(m, reports);
    verify(m);
}

void comparisonComplements() {
    using enum Op;
    constexpr Word values[]{0, 1, ~Word{}, Word{1} << 63, 0x7ff8000000000001ULL};
    for (auto op : {EQ, NE, ULT, ULE, SLT, SLE, FEQ, FLT, FLE}) {
        Module m;
        auto& f = m.functions.emplace_back("negated mask", Type::mask);
        auto x = f.parameter(0, Type::u64), y = f.parameter(0, Type::u64);
        auto comparison = f.compute(0, op, Type::mask, {x, y});
        f.ret(0, f.compute(0, NOT, Type::mask, {comparison}));
        auto original = lower(m, false);
        simplifyChecked(m);
        auto expectNot = op == FEQ || op == FLT || op == FLE;
        CHECK((f.nodes[f.blocks[0].end.value].op == NOT) == expectNot);
        auto after = lower(m);
        for (Word a : values)
            for (Word b : values)
                CHECK(run(after, {a, b}) == run(original, {a, b}));
    }
}

void simpleTernaries() {
    using enum Op;
    for (auto op : {IMAD, IADD3, SEL}) {
        for (unsigned variant = 0; variant < 3; ++variant) {
            Module m;
            auto& f = m.functions.emplace_back("simpler operands", Type::u64);
            auto a = f.parameter(0, Type::u64), b = f.parameter(0, Type::u64);
            auto zero = f.constant(0, 0, Type::u64);
            auto one = f.constant(0, 1, Type::u64);
            Id value;
            if (op == SEL) {
                auto pred = f.compute(0, variant ? EQ : NE, Type::mask, {a, zero});
                value = f.compute(0, op, Type::u64, {pred, b, variant == 2 ? a : one});
            } else {
                std::array args{a, b, op == IMAD && variant ? one : zero};
                std::swap(args[2], args[variant]);
                value = f.compute(0, op, Type::u64, {args[0], args[1], args[2]});
            }
            f.ret(0, value);
            auto before = lower(m, false);
            simplifyChecked(m);
            for (auto id : f.blocks[0].code) {
                auto code = f.nodes[id].op;
                if (op == SEL) CHECK(code != EQ && code != NE);
                else if (op != IMAD || variant != 2) CHECK(code != op);
            }
            auto after = lower(m);
            for (Word x : {Word{0}, Word{1}, ~Word{}, Word{1} << 63})
                CHECK(run(after, {x, 37}) == run(before, {x, 37}));
        }
    }
    Module m;
    auto& f = m.functions.emplace_back("zero factor still evaluates", Type::u64);
    auto zero = f.constant(0, 0, Type::u64), x = f.parameter(0, Type::u64);
    auto divide = f.compute(0, UDIV, Type::u64, {zero, x});
    f.ret(0, f.compute(0, IMAD, Type::u64, {divide, zero, x}));
    simplifyChecked(m);
    auto p = lower(m);
    run(p, {0}, vm::Fault::divideByZero);
    CHECK(run(p, {39}) == 39);
}

void reusedCondition() {
    Module m;
    auto& f = m.functions.emplace_back("reuse comparison", Type::u64);
    auto x = f.parameter(0, Type::u64), a = f.parameter(0, Type::u64), b = f.parameter(0, Type::u64);
    auto equal = f.compute(0, Op::EQ, Type::mask, {x, f.constant(0, 0, Type::u64)});
    auto pick = f.compute(0, Op::SEL, Type::u64, {equal, a, b});
    f.ret(0, f.compute(0, Op::ADD, Type::u64, {equal, pick}));
    auto before = lower(m, false);
    auto reports = optimize(m, 1);
    CHECK(std::ranges::any_of(reports, [](const auto& r) { return r.pass == "gvn"; }));
    CHECK(f.nodes[pick].inputs == std::vector<Id>({x, b, a}));
    auto after = lower(m);
    for (auto v : {Word{}, ~Word{}, Word{1} << 63})
        CHECK(run(before, {v, 12, 38}) == run(after, {v, 12, 38}));
    CHECK(optimize(m, 1).empty());
}

void rawConversions() {
    using enum Type;
    constexpr Word values[]{0, 1, 2, ~Word{0}, Word{1} << 63, 0x7ff0000000000001ULL};
    for (Type via : {pointer, i64, f64, mask}) {
        Module m;
        auto& f = m.functions.emplace_back("roundtrip", u64);
        Id x = f.parameter(0, u64);
        Id y = f.compute(0, Op::MOV, via, {x});
        f.ret(0, f.compute(0, Op::MOV, u64, {y}));
        simplifyChecked(m);
        auto p = lower(m);
        CHECK(p.code.size() == 2);
        CHECK(p.functions[0].slots == 2);
        for (Word value : values) CHECK(run(p, {value}) == value);
    }
    for (Op op : {Op::SHR, Op::SAR, Op::BFE, Op::AND, Op::MOV}) {
        for (Index w : {1u, 2u}) {
            Module m;
            auto& f = m.functions.emplace_back("normalize", u64);
            Id x = f.parameter(0, u64);
            Id value = x;
            if (op == Op::SHR || op == Op::SAR)
                value = f.compute(0, op, u64, {x, f.constant(0, 128 - w, u64)});
            else if (op == Op::AND)
                value = f.compute(0, op, u64, {x, f.constant(0, (1u << w) - 1, u64)});
            else if (op == Op::BFE)
                value = f.compute(0, op, u64, {x}, vm::bitField(4, w));
            Id test = f.compute(0, Op::NE, mask, {value, f.constant(0, 0, u64)});
            Id bit = f.compute(0, Op::NEG, i64, {test});
            f.ret(0, f.compute(0, Op::MOV, u64, {bit}));
            auto before = lower(m);
            simplifyChecked(m);
            auto after = lower(m);
            if (w == 1 && (op == Op::SHR || op == Op::AND || op == Op::BFE))
                CHECK(after.code.size() == 2);
            for (Word v : values) CHECK(run(before, {v}) == run(after, {v}));
        }
    }
}

std::size_t count(const Function& f, Kind kind) {
    std::size_t n = 0;
    for (Id b : CFG(f).order)
        for (Id id : f.blocks[b].code)
            n += f.nodes[id].kind == kind;
    return n;
}

// The second edge is dead, although its target cannot be deleted. Its value
// must not prevent propagation through the live edge.
void constantEdges() {
    Module m;
    auto& f = m.functions.emplace_back("known", Type::i64);
    Id branch = f.addBlock(), exit = f.addBlock(), fault = f.addBlock();
    Id zero = f.constant(0, 0), six = f.constant(0, 6);
    Id cond = f.compute(0, Op::SLT, Type::mask, {zero, six});
    f.branch(0, cond, {branch, {six}}, {branch, {zero}});
    Id p = f.parameter(branch, Type::i64);
    Id seven = f.constant(branch, 7);
    Id value = f.compute(branch, Op::MUL, Type::i64, {p, seven});
    f.branch(branch, value, {exit, {value}}, {fault});
    f.ret(exit, f.parameter(exit, Type::i64));
    f.ret(fault, f.compute(fault, Op::SDIV, Type::i64, {six, zero}));

    CHECK(run(lower(m, false)) == 42);
    std::vector<PassReport> reports;
    simplify(m, reports);
    verify(m);
    CHECK(!reports.empty() && reports.front().pass == "sccp");
    CHECK(CFG(f).order.size() == 3 && size(f) == 4);
    CHECK(f.blocks[exit].parameters.empty() && f.blocks[branch].parameters.empty());
    CHECK(count(f, Kind::compute) == 0);
    CHECK(run(lower(m)) == 42);
}

// The induction variable initially looks constant. Once its backedge is
// executable, both the comparison and the exit must be visited again.
void loopFacts() {
    Module m;
    auto& f = m.functions.emplace_back("loop", Type::i64);
    Id header = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    Id x = f.parameter(0, Type::i64), zero = f.constant(0, 0), one = f.constant(0, 1);
    Id i = f.parameter(header, Type::i64), dead = f.parameter(header, Type::i64);
    Id invariant = f.parameter(header, Type::i64), n = f.constant(0, 7);
    f.jump(0, header, {zero, x, x});
    auto c = f.compute(header, Op::SLT, Type::mask, {i, n});
    f.branch(header, c, {body}, {done});
    Id next = f.compute(body, Op::ADD, Type::i64, {i, one});
    Id nextDead = f.compute(body, Op::ADD, Type::i64, {dead, one});
    f.jump(body, header, {next, nextDead, invariant});
    f.ret(done, f.compute(done, Op::ADD, Type::i64, {i, invariant}));

    CHECK(run(lower(m, false), {20}) == 27);
    simplifyChecked(m);
    CHECK(f.blocks[header].parameters == std::vector<Id>{i});
    CHECK(f.blocks[0].end.yes.arguments == std::vector<Id>{zero});
    CHECK(f.blocks[body].end.yes.arguments == std::vector<Id>{next});
    CHECK(run(lower(m), {20}) == 27);
}

void memoryAndTraps() {
    Module m;
    auto& f = m.functions.emplace_back("effects", Type::i64);
    m.globals = {19};
    Id divisor = f.parameter(0, Type::i64);
    Id ptr = f.parameter(0, Type::pointer);
    Id floating = f.parameter(0, Type::f64);
    Id addr = f.emit(0, {Kind::global, Type::pointer, 1});
    Id before = f.emit(0, {Kind::load, Type::i64, 0, {addr}});
    f.emit(0, {Kind::store, Type::unit, 0, {ptr, f.constant(0, 28)}});
    Id after = f.emit(0, {Kind::load, Type::i64, 0, {addr}});
    f.compute(0, Op::SDIV, Type::i64, {before, divisor});
    f.compute(0, Op::F2I, Type::i64, {floating});
    f.emit(0, {Kind::load, Type::i64, 0, {f.compute(0, Op::MOV, Type::pointer, {divisor})}});
    f.ret(0, f.compute(0, Op::SUB, Type::i64, {after, before}));
    auto check = [](const vm::Program& p) {
        CHECK(run(p, {1, vm::globalBase, 0}) == 9);
        run(p, {0, 1, 0}, vm::Fault::divideByZero);
        run(p, {1, 1, 0x7ff0000000000000}, vm::Fault::conversion);
        run(p, {~Word(0), 1, 0}, vm::Fault::address);
    };
    check(lower(m, false));
    simplifyChecked(m);
    check(lower(m));

    for (auto op : {Op::SDIV, Op::SREM, Op::UDIV, Op::UREM, Op::F2I, Op::F2U}) {
        Module bad;
        auto& g = bad.functions.emplace_back("dead fault", Type::i64);
        Id zero = g.constant(0, 0);
        if (op == Op::F2I || op == Op::F2U)
            g.compute(0, op, Type::i64, {g.constant(0, 0x7ff8000000000000, Type::f64)});
        else
            g.compute(0, op, Type::i64, {zero, zero});
        g.ret(0, zero);
        simplifyChecked(bad);
        run(lower(bad), {}, op == Op::F2I || op == Op::F2U ? vm::Fault::conversion : vm::Fault::divideByZero);
    }
}

void globalFields() {
    using enum Type;
    for (bool reverse : {false, true}) {
        for (Word delta : {Word(1), Word(2), (Word(1) << 40) + 1, Word(0) - vm::globalBase}) {
            Module m;
            m.globals = {17, 31};
            auto& f = m.functions.emplace_back("record", u64);
            Id x = f.parameter(0, u64);
            Id base = f.emit(0, {Kind::global, pointer, 1}), offset = f.constant(0, delta, u64);
            if (reverse) std::swap(base, offset);
            Id p = f.compute(0, Op::ADD, pointer, {base, offset});
            Id target = f.emit(0, {Kind::global, pointer, 2});
            f.emit(0, {Kind::store, unit, 0, {target, x}});
            f.ret(0, f.emit(0, {Kind::load, u64, 0, {p}}));
            auto original = lower(m, false);
            simplifyChecked(m);
            const auto& load = f.nodes[f.blocks[0].end.value];
            const auto& field = f.nodes[load.inputs.at(0)];
            CHECK((field.kind == Kind::global) == (delta == 1));
            auto optimized = lower(m);
            for (auto* program : {&original, &optimized}) {
                if (delta == 1) {
                    CHECK(field.data == 2);
                    CHECK(run(*program, {0xabcdef}) == 0xabcdef);
                } else if (delta != 2) {
                    // Never dereference one-past the record in this test.
                    run(*program, {7}, vm::Fault::address);
                }
            }
        }
    }
}

void opaqueQueries() {
    Module m;
    auto& f = m.functions.emplace_back("sys", Type::i64);
    Id x = f.parameter(0, Type::i64);
    Id query = probes::emit(f, 0, Type::i64, 0, {x});
    probes::emit(f, 0, Type::i64, 1);
    Id next = f.addBlock();
    f.jump(0, next);
    Id duplicate = probes::emit(f, next, Type::i64, 0, {x});
    probes::emit(f, next, Type::i64, 0, {f.constant(next, 3)});
    probes::emit(f, next, Type::i64, 1);
    f.ret(next, f.compute(next, Op::ADD, Type::i64, {query, duplicate}));
    auto check = [&](unsigned expected) {
        unsigned queries = 0, draws = 0;
        vm::Machine machine(lower(m), {},
                            {probes::handler(1, 5,
                                             [&](auto args, auto result) {
                                                 ++queries;
                                                 result[0] = args[0] + 2;
                                                 return true;
                                             }),
                             probes::handler(0, 1, [&](auto, auto result) {
                                 result[0] = ++draws;
                                 return true;
                             })});
        machine.entryFrame()[1] = 5;
        CHECK(machine.execute());
        CHECK(machine.entryFrame()[0] == 14);
        CHECK(queries == expected && draws == 2);
    };
    check(3);
    simplifyChecked(m);
    check(3);
}

void valueScopes() {
    Module m;
    auto& f = m.functions.emplace_back("scopes", Type::i64);
    Id left = f.addBlock(), right = f.addBlock(), end = f.addBlock();
    Id x = f.parameter(0, Type::i64), y = f.parameter(0, Type::i64);
    Id sum = f.compute(0, Op::ADD, Type::i64, {x, y});
    f.branch(0, x, {left}, {right});
    for (Id b : {left, right}) {
        Id shared = f.compute(b, Op::ADD, Type::i64, {y, x});
        Id twice = f.compute(b, Op::ADD, Type::i64, {shared, sum});
        Id shift = f.compute(b, Op::SHL, Type::i64, {twice, f.constant(b, 64)});
        f.jump(b, end, {shift});
    }
    f.ret(end, f.parameter(end, Type::i64));
    simplifyChecked(m);
    CHECK(count(f, Kind::compute) == 3); // ADD and one independent doubling in each sibling
    CHECK(run(lower(m), {3, 7}) == 20);
    CHECK(run(lower(m), {0, 7}) == 14);
}

void floating() {
    Module m;
    auto& f = m.functions.emplace_back("fp", Type::f64);
    Id input = f.parameter(0, Type::f64);
    Id half = f.constant(0, std::bit_cast<Word>(0.5), Type::f64);
    Id zero = f.compute(0, Op::FSUB, Type::f64, {half, half});
    f.ret(0, f.compute(0, Op::FADD, Type::f64, {input, zero}));

    simplifyChecked(m);
    CHECK(count(f, Kind::compute) == 1);
    auto p = lower(m);
    CHECK(run(p, {Word(1) << 63}) == 0);
    CHECK(run(p, {0x7ff8000000000012}) == 0x7ff8000000000000);
}

void symmetricFloats() {
    constexpr Word samples[]{0,
                             Word(1) << 63,
                             1,
                             0x7fefffffffffffffull,
                             0x7ff0000000000000ull,
                             0xfff0000000000000ull,
                             0x7ff0000000000001ull,
                             0xfff8000000007654ull};
    for (Op op : {Op::FADD, Op::FEQ, Op::FMIN, Op::FMAX, Op::FSUB, Op::FDIV}) {
        Module m;
        auto type = op == Op::FEQ ? Type::mask : Type::f64;
        auto& f = m.functions.emplace_back("symmetric", type);
        auto a = f.parameter(0, Type::f64), b = f.parameter(0, Type::f64), choose = f.parameter(0, Type::u64);
        auto x = f.compute(0, op, type, {a, b});
        auto y = f.compute(0, op, type, {b, a});
        f.ret(0, f.compute(0, Op::SEL, type, {choose, x, y}));
        auto original = lower(m, false);
        simplifyChecked(m);
        const auto code = lower(m);
        CHECK(count(f, Kind::compute) == ((op == Op::FSUB || op == Op::FDIV) ? 3u : 1u));
        for (Word u : samples)
            for (Word v : samples)
                for (Word c : {0, 1})
                    CHECK(run(code, {u, v, c}) == run(original, {u, v, c}));
    }
}

// Programs drawn from a defined unsigned subset. Compare the original IR,
// promoted IR and optimized IR against the same operations on native words.
void differential() {
    std::mt19937_64 random(34382);
    for (int test = 0; test < 32; ++test) {
        Module m;
        auto& f = m.functions.emplace_back("generated", Type::u64);
        f.locals = 1;
        f.scalars = {0};
        Id input = f.parameter(0, Type::u64);
        Id storage = f.emit(0, {Kind::local, Type::pointer, 0});
        auto put = [&](Id b, Id value) { f.emit(b, {Kind::store, Type::unit, 0, {storage, value}}); };
        auto get = [&](Id b) { return f.emit(b, {Kind::load, Type::u64, 0, {storage}}); };
        put(0, input);
        std::array<Word, 8> seed;
        for (auto& word : seed)
            word = random();
        Id block = 0;
        for (Word k : seed) {
            Id yes = f.addBlock(), no = f.addBlock(), merge = f.addBlock();
            Id c = f.constant(block, k, Type::u64);
            Id v = get(block);
            Id flag = f.compute(block, Op::AND, Type::u64, {c, v});
            flag = f.compute(block, Op::AND, Type::u64, {flag, f.constant(block, 1, Type::u64)});
            f.branch(block, flag, {yes}, {no});
            put(yes, f.compute(yes, Op::MUL, Type::u64, {v, c}));
            put(no, f.compute(no, Op::ADD, Type::u64, {c, v}));
            f.jump(yes, merge);
            f.jump(no, merge);
            block = merge;
        }
        f.ret(block, get(block));
        auto original = lower(m, false);
        CHECK(promote(f) == 1);
        auto promoted = lower(m, true);
        simplifyChecked(m);
        auto optimized = lower(m, true);
        for (int i = 0; i < 8; ++i) {
            Word x = random(), expected = x;
            for (Word k : seed)
                expected = (expected & k & 1) ? expected * k : expected + k;
            CHECK(run(original, {x}) == expected);
            CHECK(run(promoted, {x}) == expected);
            CHECK(run(optimized, {x}) == expected);
        }
    }
}
} // namespace

int main() {
    reusedCondition();
    simpleTernaries();
    comparisonComplements();
    rawConversions();
    constantEdges();
    loopFacts();
    memoryAndTraps();
    globalFields();
    opaqueQueries();
    valueScopes();
    floating();
    symmetricFloats();
    differential();
    std::cout << "SSA simplification checks passed\n";
}
