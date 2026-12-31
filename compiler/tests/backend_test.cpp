#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "opcodes.hpp"
#include "sys_probe.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <random>
#include <span>
#include <stdexcept>
#include <string>

using namespace advcc::ir;
namespace vm = adventure::vm;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
// One-based fixture addresses. Preserve the null and out-of-range sentinels.
constexpr Word addr(Word index) {
    return index && index != ~Word{} ? vm::globalBase + index - 1 : index;
}
void scan() {
    Module m;
    auto& f = m.functions.emplace_back("add_chain", Type::i64);
    Id sum = f.parameter(0, Type::i64);
    const Id one = f.constant(0, 1);
    for (int k = 0; k < 1000; ++k)
        sum = f.compute(0, Op::ADD, Type::i64, {sum, one});
    f.ret(0, sum);
    // The dead block deliberately lacks a terminator.
    f.emit(f.addBlock(), {Kind::constant, Type::i64, 0});
    CHECK(lower(m, false).functions[0].slots >= 1000);
    auto basic = lower(m, Lowering::compact);
    CHECK(basic.functions[0].slots == 3);
    vm::Machine unoptimized(basic, {.words = vm::globalBase + 3, .budget = 1002});
    unoptimized.entryFrame()[1] = 42;
    CHECK(unoptimized.execute() && unoptimized.entryFrame()[0] == 1042);
    const auto p = lower(m);
    CHECK(p.functions[0].slots <= 3);
    CHECK(p.extensions == 0 && p.code.size() == 1001);
    vm::Machine machine(p, {.words = vm::globalBase + 3, .budget = 1001});
    machine.entryFrame()[1] = 42;
    CHECK(machine.execute() && machine.entryFrame()[0] == 1042);

    f.locals = none - 1;
    try {
        lower(m);
        CHECK(false);
    } catch (const std::length_error&) {
    }
}

void carried(Lowering mode) {
    Module m;
    auto& f = m.functions.emplace_back("invariant", Type::i64);
    const Id loop = f.addBlock(), body = f.addBlock(), exit = f.addBlock();
    const Id start = f.parameter(0, Type::i64);
    const Id one = f.constant(0, 1);
    const Id limit = f.compute(0, Op::ADD, Type::i64, {start, f.constant(0, 20)});
    f.jump(0, loop, {start, one});
    const Id index = f.parameter(loop, Type::i64), sum = f.parameter(loop, Type::i64);
    // limit is dead after this use on the linear trace, but live across the backedge.
    const Id more = f.compute(loop, Op::SLT, Type::mask, {index, limit});
    f.branch(loop, more, {body}, {exit});
    const Id next = f.compute(body, Op::ADD, Type::i64, {index, one});
    const Id total = f.compute(body, Op::ADD, Type::i64, {sum, index});
    f.jump(body, loop, {next, total});
    f.ret(exit, sum);
    vm::Machine machine(lower(m, mode));
    for (Word i : {0, 1, 12, 77}) {
        machine.entryFrame()[1] = i;
        CHECK(machine.execute() && machine.entryFrame()[0] == 191 + 20 * i);
    }
}

// A self-edge permutes eight cells simultaneously. Both arms of a branch
// carry arguments, including repeated sources and independent cycles.
void permutations(Lowering mode) {
    std::mt19937 gen(34);
    for (int round = 0; round < 60; ++round) {
        std::array<unsigned, 8> permutation{1, 0, 3, 2, 5, 6, 7, 4};
        if (round) std::shuffle(permutation.begin(), permutation.end(), gen);
        if (round % 2)
            for (unsigned i = 0; i < 3; ++i)
                permutation[i] = gen() % 8;
        Module m;
        auto& f = m.functions.emplace_back("parallel_copy");
        const Id head = f.addBlock(), out = f.addBlock();
        const Id one = f.constant(0, 1);
        std::vector<Id> initial, state, shuffled;
        for (unsigned i = 0; i < 8; ++i) {
            initial.push_back(f.constant(0, 10 + i));
            state.push_back(f.parameter(head, Type::i64));
        }
        for (unsigned pos : permutation)
            shuffled.push_back(state[pos]);
        const Id count = f.parameter(head, Type::i64);
        initial.push_back(f.parameter(0, Type::i64));
        f.jump(0, head, initial);
        shuffled.push_back(f.compute(head, Op::SUB, Type::i64, {count, one}));
        f.branch(head, count, {head, shuffled}, {out, state});
        for (unsigned i = 0; i < 8; ++i) {
            const Id item = f.parameter(out, Type::i64);
            const Id ptr = f.emit(out, {Kind::global, Type::pointer, i + 1});
            f.emit(out, {Kind::store, Type::unit, 0, {ptr, item}});
        }
        f.ret(out);
        m.globals.resize(8);
        vm::Machine machine(lower(m, mode));
        for (unsigned iterations : {0, 1, 2, 7}) {
            machine.entryFrame()[0] = iterations;
            CHECK(machine.execute());
            for (unsigned i = 0; i < 8; ++i) {
                unsigned from = i;
                for (unsigned j = 0; j < iterations; ++j)
                    from = permutation[from];
                CHECK(machine.memory()[i + vm::globalBase] == 10 + from);
            }
        }
    }
}

void edgeChoice(Lowering mode) {
    Module m;
    auto& f = m.functions.emplace_back("choice", Type::i64);
    const Id join = f.addBlock();
    const Id arg = f.parameter(0, Type::i64);
    const Id yes = f.constant(0, 123), no = f.constant(0, 456);
    f.branch(0, arg, {join, {yes}}, {join, {no}});
    f.ret(join, f.parameter(join, Type::i64));
    vm::Machine machine(lower(m, mode));
    for (Word x : {0, 1, 0}) {
        machine.entryFrame()[1] = x;
        CHECK(machine.execute() && machine.entryFrame()[0] == (x ? 123 : 456));
    }
}

void sharedReturn() {
    using enum Type;
    Module m;
    auto& f = m.functions.emplace_back("conditional result", u64);
    const Id hit = f.addBlock(), done = f.addBlock();
    const Id x = f.parameter(0, u64), y = f.parameter(0, u64);
    f.branch(0, x, {hit}, {done, {f.constant(0, 99, u64)}});
    const Id result = f.compute(hit, Op::UDIV, u64, {y, x});
    f.jump(hit, done, {result});
    f.ret(done, f.parameter(done, u64));
    for (bool optimize : {false, true}) {
        const auto p = lower(m, optimize);
        if (optimize) {
            const auto div = std::ranges::find(p.code, Op::UDIV, &vm::Instruction::op);
            CHECK(div != p.code.end() && div->mode(0) == vm::Mode::local && div->value[0] == 0);
            CHECK(std::ranges::count(p.code, Op::MOV, &vm::Instruction::op) == 1);
            CHECK(std::ranges::count(p.code, Op::JMP, &vm::Instruction::op) == 0);
        }
        vm::Machine machine(p);
        for (Word input : {0, 1, 8, 0, 3}) {
            machine.entryFrame()[1] = input;
            machine.entryFrame()[2] = 127;
            CHECK(machine.execute() && machine.entryFrame()[0] == (input ? 127 / input : 99));
        }
    }
}

void loopEntrySlots() {
    using enum Type;
    Module m;
    auto& f = m.functions.emplace_back("loop entry", u64);
    const Id head = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    const Id x = f.parameter(0, u64), one = f.constant(0, 1, u64);
    const Id first = f.compute(0, Op::ADD, u64, {x, one});
    f.jump(0, head, {f.constant(0, 3, u64), first});
    const Id count = f.parameter(head, u64), value = f.parameter(head, u64);
    f.branch(head, count, {body}, {done});
    const Id less = f.compute(body, Op::SUB, u64, {count, one});
    const Id more = f.compute(body, Op::ADD, u64, {value, count});
    f.jump(body, head, {less, more});
    f.ret(done, value);
    for (bool optimize : {false, true}) {
        const auto p = lower(m, optimize);
        if (optimize) {
            // Initializing the count must not evict the second parameter.
            CHECK(p.code.at(0).op == Op::ADD && p.code.at(1).op == Op::MOV);
            CHECK(p.code[1].mode(1) == vm::Mode::immediate && p.code[1].value[1] == 3);
            CHECK(p.code[1].value[0] != p.code[0].value[0]);
        }
        vm::Machine machine(p);
        for (Word input : {Word(0), ~Word(0), Word(1) << 63}) {
            machine.entryFrame()[1] = input;
            CHECK(machine.execute() && machine.entryFrame()[0] == input + 7);
        }
    }
}

// Two arms update an accumulator. Either may overwrite it on its
// backedge, except when a second argument still needs the old value.
void accumulatorEdges() {
    using enum Type;
    for (unsigned variant = 0; variant < 4; ++variant) {
        const bool keep = variant & 1;
        const bool cast = variant & 2;
        Module m;
        auto& f = m.functions.emplace_back("accumulator", u64);
        const Id head = f.addBlock(), body = f.addBlock(), yes = f.addBlock(), no = f.addBlock();
        const Id done = f.addBlock(), seed = f.parameter(0, u64);
        const Id one = f.constant(0, 1, u64);
        f.jump(0, head, {seed, one, f.parameter(0, u64)});
        const Id x = f.parameter(head, u64), y = f.parameter(head, u64), i = f.parameter(head, u64);
        f.branch(head, i, {body}, {done});
        const Id down = f.compute(body, Op::SUB, u64, {i, one});
        f.branch(body, f.compute(body, Op::AND, u64, {i, one}), {yes}, {no});
        auto forward = [&](Id block, Id result) {
            if (cast) {
                // Packed child links become pointers and back. Only the
                // representation changes, including for all-ones bit patterns.
                result = f.compute(block, Op::MOV, pointer, {result});
                result = f.compute(block, Op::MOV, u64, {result});
            }
            f.jump(block, head, {result, keep ? x : y, down});
        };
        forward(yes, f.compute(yes, Op::IMAD, u64, {x, i, one}));
        forward(no, f.compute(no, Op::XOR, u64, {x, i}));
        f.ret(done, f.compute(done, Op::ADD, u64, {x, y}));

        for (bool optimize : {false, true}) {
            const auto p = lower(m, optimize);
            if (optimize && !keep) {
                // The last producer on either unconditional edge writes
                // straight into the accumulator, with no extra MOV.
                for (Op op : {Op::IMAD, Op::XOR}) {
                    auto it = std::ranges::find(p.code, op, &vm::Instruction::op);
                    CHECK(it != p.code.end() && it->value[0] == it->value[1]);
                }
            }
            vm::Machine machine(p);
            for (Word input : {Word(0), Word(13), ~Word(0)}) {
                for (Word n : {0, 1, 2, 7, 18}) {
                    Word value = input, prior = 1;
                    for (Word j = n; j; --j) {
                        if (keep) prior = value;
                        value = j & 1 ? value * j + 1 : value ^ j;
                    }
                    machine.entryFrame()[1] = input;
                    machine.entryFrame()[2] = n;
                    CHECK(machine.execute() && machine.entryFrame()[0] == value + prior);
                }
            }
        }
    }
}

// The skipped arm of a fixed-size scan forwards a count. An inner
// loop on the other arm can keep the count's slot live in RPO.
void forwardLatch() {
    using enum Type;
    for (bool readOld : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("forward count", u64);
        const Id bits = f.parameter(0, u64), one = f.constant(0, 1, u64), zero = f.constant(0, 0, u64);
        const Id head = f.addBlock(), body = f.addBlock(), latch = f.addBlock(), done = f.addBlock();
        const Id add = f.addBlock(), inner = f.addBlock(), advance = f.addBlock(), save = f.addBlock();
        f.jump(0, head, {zero, zero});
        const Id count = f.parameter(head, u64), i = f.parameter(head, u64);
        f.branch(head, f.compute(head, Op::ULT, mask, {i, f.constant(head, 8, u64)}), {body}, {done});
        const Id word = f.compute(body, Op::SHR, u64, {bits, i});
        f.branch(body, f.compute(body, Op::AND, u64, {word, one}), {add}, {latch, {count}});
        const Id more = f.compute(add, Op::ADD, u64, {count, one});
        f.jump(add, inner, {count});
        const Id j = f.parameter(inner, u64);
        f.branch(inner, j, {advance}, {save});
        f.jump(advance, inner, {f.compute(advance, Op::SUB, u64, {j, one})});
        f.jump(save, latch, {more});
        const Id next = f.parameter(latch, u64);
        Id pos = f.compute(latch, Op::ADD, u64, {i, one});
        if (readOld) pos = f.compute(latch, Op::ADD, u64, {pos, count});
        f.jump(latch, head, {next, pos});
        f.ret(done, count);

        for (bool optimize : {false, true}) {
            const auto p = lower(m, optimize);
            if (optimize && !readOld) {
                // Two initial values, one increment on the hot path
                // and one return. No copies via a third temporary.
                CHECK(std::ranges::count(p.code, Op::MOV, &vm::Instruction::op) <= 4);
            }
            vm::Machine machine(p);
            for (Word input = 0; input < 256; ++input) {
                Word expected = 0, index = 0;
                while (index < 8) {
                    Word bit = (input >> index) & 1;
                    index += 1 + (readOld ? expected : 0);
                    expected += bit;
                }
                machine.entryFrame()[1] = input;
                CHECK(machine.execute() && machine.entryFrame()[0] == expected);
            }
        }
    }
}

// The skip path keeps count in its header slot. RPO visits the latch
// before the early return, which still needs the previous count.
void skippedUpdate() {
    using enum Type;
    Module m;
    auto& f = m.functions.emplace_back("skip or stop", u64);
    const Id bits = f.parameter(0, u64), stop = f.parameter(0, u64);
    const Id one = f.constant(0, 1, u64), zero = f.constant(0, 0, u64);
    const Id head = f.addBlock(), body = f.addBlock(), latch = f.addBlock(), done = f.addBlock();
    const Id check = f.addBlock(), stopped = f.addBlock(), add = f.addBlock(), save = f.addBlock();
    f.jump(0, head, {zero, zero});
    const Id count = f.parameter(head, u64), i = f.parameter(head, u64);
    f.branch(head, f.compute(head, Op::ULT, mask, {i, f.constant(head, 8, u64)}), {body}, {done});
    const Id word = f.compute(body, Op::SHR, u64, {bits, i});
    f.branch(body, f.compute(body, Op::AND, u64, {word, one}), {check}, {latch, {count}});
    f.branch(check, f.compute(check, Op::EQ, mask, {i, stop}), {stopped}, {add});
    f.ret(stopped, f.compute(stopped, Op::ADD, u64, {count, f.constant(stopped, 16, u64)}));
    const Id more = f.compute(add, Op::ADD, u64, {count, one});
    f.jump(add, save);
    f.jump(save, latch, {more});
    const Id next = f.parameter(latch, u64);
    f.jump(latch, head, {next, f.compute(latch, Op::ADD, u64, {i, one})});
    f.ret(done, count);

    for (bool optimize : {false, true}) {
        const auto p = lower(m, optimize);
        if (optimize) {
            // Two initial values, one return and a copy only on update.
            CHECK(std::ranges::count(p.code, Op::MOV, &vm::Instruction::op) <= 4);
        }
        vm::Machine machine(p);
        for (Word input = 0; input < 256; ++input) {
            for (Word limit = 0; limit <= 8; ++limit) {
                Word expected = 0;
                for (Word j = 0; j < 8; ++j) {
                    if (!(input & (Word{1} << j))) continue;
                    if (j == limit) {
                        expected += 16;
                        break;
                    }
                    ++expected;
                }
                machine.entryFrame()[1] = input;
                machine.entryFrame()[2] = limit;
                CHECK(machine.execute() && machine.entryFrame()[0] == expected);
            }
        }
    }
}

// CALL, CALLR and SYS all return into the same scratch cell. It
// survives a single-parameter edge, but not an intervening clobber.
void joinedCalls() {
    using enum Type;
    enum class Use { first, literal, call, again };
    for (auto use : {Use::first, Use::literal, Use::call, Use::again}) {
        Module m;
        m.globals = {37};
        auto& f = m.functions.emplace_back("choose callback", u64);
        const Id mode = f.parameter(0, u64), input = f.parameter(0, u64), cb = f.parameter(0, pointer);
        const Id test = f.addBlock(), select = f.addBlock(), direct = f.addBlock(), indirect = f.addBlock();
        const Id system = f.addBlock(), join = f.addBlock();
        const Id skip = f.compute(0, Op::EQ, mask, {mode, f.constant(0, 3, u64)});
        f.branch(0, skip, {join, {f.constant(0, 53, u64)}}, {test});
        f.branch(test, mode, {select}, {direct});
        f.branch(select, f.compute(select, Op::AND, u64, {mode, f.constant(select, 1, u64)}), {indirect},
                 {system});
        f.jump(direct, join, {f.emit(direct, {Kind::call, u64, 1, {input}})});
        f.jump(indirect, join, {f.emit(indirect, {Kind::callIndirect, u64, 0, {cb, input}})});
        f.jump(system, join, {probes::emit(f, system, u64, 0, {input})});
        const Id x = f.parameter(join, u64);
        Id more = f.constant(join, 3, u64);
        if (use == Use::literal)
            more = f.emit(join, {Kind::load, u64, 0, {f.constant(join, vm::globalBase, pointer)}});
        if (use == Use::call) more = f.emit(join, {Kind::call, u64, 1, {more}});
        Id result = f.compute(join, Op::ADD, u64, {x, more});
        if (use == Use::again) {
            const Id twice = f.emit(join, {Kind::call, u64, 1, {result}});
            result = f.compute(join, Op::ADD, u64, {twice, x});
        }
        f.ret(join, result);
        auto& g = m.functions.emplace_back("double", u64);
        const Id a = g.parameter(0, u64);
        g.ret(0, g.compute(0, Op::ADD, u64, {a, a}));
        for (bool optimize : {false, true}) {
            const auto p = lower(m, optimize);
            if (optimize && use == Use::first) {
                // Three outgoing arguments and the constant fallback.
                CHECK(std::ranges::count(p.code, Op::MOV, &vm::Instruction::op) == 4);
            }
            auto host = probes::handler(1, 11, [](auto in, auto out) {
                out[0] = in[0] + 9;
                return in[0] != 0;
            });
            for (Word mode : {1, 2}) {
                vm::Machine bad(p, {}, {host});
                bad.entryFrame()[1] = mode;
                CHECK(bad.execute().fault == (mode == 1 ? vm::Fault::functionPointer : vm::Fault::system));
            }
            vm::Machine machine(p, {}, {host});
            auto frame = machine.entryFrame();
            frame[3] = 2;
            for (Word choice : {0, 1, 2, 3}) {
                for (Word n : {Word(1), Word(11), ~Word(0)}) {
                    frame[1] = choice;
                    frame[2] = n;
                    const Word value = choice == 3 ? 53 : choice == 2 ? n + 9 : n * 2;
                    Word expected = value + (use == Use::literal ? 37 : use == Use::call ? 6 : 3);
                    if (use == Use::again) expected = expected * 2 + value;
                    CHECK(machine.execute() && frame[0] == expected);
                }
            }
        }
    }
}

void rawMove() {
    using enum Type;
    for (bool indirect : {false, true}) {
        Module m;
        m.globals = {std::bit_cast<Word>(2.5), 0x7ff8000000000001ULL};
        auto& f = m.functions.emplace_back("raw copy", u64);
        const Id input = f.parameter(0, indirect ? pointer : u64);
        const Id raw = indirect ? f.emit(0, {Kind::load, u64, 0, {input}}) : input;
        const Id view = f.compute(0, Op::MOV, f64, {raw});
        f.ret(0, f.compute(0, Op::F2U, u64, {view}));
        for (bool optimize : {false, true}) {
            const auto p = lower(m, optimize);
            if (optimize && !indirect) CHECK(p.code.size() == 2 && p.code[0].op == Op::F2U);
            if (indirect) CHECK(vm::Machine(p).execute().fault == vm::Fault::address);
            vm::Machine conversion(p);
            conversion.entryFrame()[1] = indirect ? addr(2) : m.globals[1];
            CHECK(conversion.execute().fault == vm::Fault::conversion);
            vm::Machine machine(p);
            machine.entryFrame()[1] = indirect ? addr(1) : m.globals[0];
            CHECK(machine.execute() && machine.entryFrame()[0] == 2);
        }
    }
}

void recursive(Lowering mode) {
    Module m;
    auto& f = m.functions.emplace_back("factorial", Type::i64);
    const Id recur = f.addBlock(), done = f.addBlock();
    const Id n = f.parameter(0, Type::i64);
    const Id one = f.constant(0, 1);
    f.branch(0, n, {recur}, {done});
    const Id prior = f.compute(recur, Op::SUB, Type::i64, {n, one});
    const Id r = f.emit(recur, {Kind::call, Type::i64, 0, {prior}});
    f.ret(recur, f.compute(recur, Op::MUL, Type::i64, {r, n}));
    f.ret(done, one);
    auto& invoke = m.functions.emplace_back("apply", Type::i64);
    const Id arg = invoke.parameter(0, Type::i64);
    const Id ptr = invoke.emit(0, {Kind::function, Type::pointer, 0});
    const Id first = invoke.emit(0, {Kind::callIndirect, Type::i64, 0, {ptr, arg}});
    const Id second = invoke.emit(0, {Kind::call, Type::i64, 0, {arg}});
    invoke.ret(0, invoke.compute(0, Op::ADD, Type::i64, {first, second}));
    m.entry = 1;
    const auto p = lower(m, mode);
    CHECK(p.entry == 1);
    vm::Machine machine(p);
    machine.entryFrame()[1] = 7;
    CHECK(machine.execute() && machine.entryFrame()[0] == 10080);
    vm::Machine tiny(p, {.words = vm::globalBase + 44});
    tiny.entryFrame()[1] = 50;
    CHECK(tiny.execute().fault == vm::Fault::stack);
}

vm::Program lowerAtLevel(Module m, unsigned level) {
    optimize(m, level);
    return lower(m, level != 0);
}

// Many early returns share one exit. Flipping the branches reverses the
// order in which the CFG discovers the thousands of incoming edges.
void largeRecursive(bool reverse) {
    using enum Type;
    constexpr Id count = 8188;
    Module m;
    auto& f = m.functions.emplace_back("countdown", u64);
    const Id x = f.parameter(0, u64);
    const Id done = f.addBlock();
    Id b = 0;
    for (Id i = 0; i < count; ++i) {
        Id next = f.addBlock();
        Id test = f.compute(b, reverse ? Op::NE : Op::EQ, mask, {x, f.constant(b, i, u64)});
        if (reverse)
            f.branch(b, test, {next}, {done});
        else
            f.branch(b, test, {done}, {next});
        b = next;
    }
    f.ret(done, x);
    Id one = f.constant(b, 1, u64);
    Id prior = f.compute(b, Op::SUB, u64, {x, one});
    Id result = f.emit(b, {Kind::call, u64, 0, {prior}});
    f.ret(b, f.compute(b, Op::ADD, u64, {result, one}));

    for (unsigned level : {0, 1, 2}) {
        auto p = lowerAtLevel(m, level);
        // The raw unoptimized variant is one instruction over the default
        // static limit, even with more than enough memory for all frames.
        vm::Options opts;
        if (level == 0) {
            opts.words = 65536;
            p.stackWords = 60000;
            CHECK(p.code.size() == opts.maxInstructions + 1);
            bool rejected = false;
            try {
                vm::validate(p, opts, {});
            } catch (const std::invalid_argument&) {
                rejected = true;
            }
            CHECK(rejected);
            ++opts.maxInstructions;
        } else {
            if (level == 1) {
                // Each test now takes one branch. The recursive tail and
                // shared return need six instructions in total. Keep the
                // size contract separate from the loader's exact boundary.
                CHECK(p.code.size() == count + 6);
                auto full = p;
                full.code.resize(opts.maxInstructions, Op::RET);
                CHECK(full.code.size() == opts.maxInstructions);
                vm::validate(full, opts, {});
                full.code.emplace_back(Op::RET);
                bool rejected = false;
                try {
                    vm::validate(full, opts, {});
                } catch (const std::invalid_argument&) {
                    rejected = true;
                }
                CHECK(rejected);
            }
            vm::Machine tiny(p, {.words = vm::globalBase + 63, .budget = 1000000});
            tiny.entryFrame()[1] = count + 64;
            CHECK(tiny.execute().fault == vm::Fault::stack);
        }
        vm::Machine machine(p, opts);
        for (Word arg : {0u, count - 1, count, count + 2}) {
            machine.entryFrame()[1] = arg;
            CHECK(machine.execute() && machine.entryFrame()[0] == arg);
        }
        machine.entryFrame()[1] = count + 2;
        CHECK(machine.invoke(p.entry, 30000).fault == vm::Fault::budget);
    }
}

// A wide backedge contains 2300 disjoint copy cycles plus the loop counter.
// Use an order-sensitive checksum so omitted swaps also affect the result.
void wideLoop() {
    using enum Type;
    constexpr Id width = 4600;
    Module m;
    auto& f = m.functions.emplace_back("swap", u64);
    const Id head = f.addBlock(), end = f.addBlock(), rounds = f.parameter(0, u64);
    std::vector<Id> args, params;
    for (Id i = 0; i < width; ++i) {
        args.push_back(f.constant(0, i, u64));
        params.push_back(f.parameter(head, u64));
    }
    std::vector<Id> next = params;
    for (Id i = 1; i < width; i += 2)
        std::swap(next[i - 1], next[i]);
    const Id one = f.constant(0, 1, u64), steps = f.parameter(head, u64);
    args.push_back(rounds);
    next.push_back(f.compute(head, Op::SUB, u64, {steps, one}));
    f.jump(0, head, std::move(args));
    f.branch(head, steps, {head, std::move(next)}, {end});
    constexpr Word multiplier = 1000003;
    const Id factor = f.constant(end, multiplier, u64);
    Id sum = params.front();
    for (Id i = 1; i < width; ++i)
        sum = f.compute(end, Op::IMAD, u64, {sum, factor, params[i]});
    f.ret(end, sum);

    for (unsigned level : {0, 1, 2}) {
        auto p = lowerAtLevel(m, level);
        vm::Options opts;
        opts.words = 16384;
        p.stackWords = 16000;
        vm::Machine machine(p, opts);
        for (Word n : {0, 1, 2, 7}) {
            machine.entryFrame()[1] = n;
            CHECK(machine.execute());
            Word expected = 0;
            for (Id i = 0; i < width; ++i)
                expected = expected * multiplier + (i ^ (n & 1));
            CHECK(machine.entryFrame()[0] == expected);
        }
    }
}

void memory(Lowering mode) {
    Module m;
    m.globals = {9};
    auto& f = m.functions.emplace_back("pointers", Type::i64);
    f.locals = 2;
    const auto first = f.emit(0, {Kind::local, Type::pointer, 0});
    const auto second = f.emit(0, {Kind::local, Type::pointer, 1});
    const auto global = f.emit(0, {Kind::global, Type::pointer, 1});
    const auto other = f.compute(0, Op::ADD, Type::pointer, {first, f.constant(0, 1)});
    const auto initial = f.emit(0, {Kind::load, Type::i64, 0, {global}});
    f.emit(0, {Kind::store, Type::unit, 0, {first, initial}});
    f.emit(0, {Kind::store, Type::unit, 0, {other, f.constant(0, 42)}});
    f.emit(0, {Kind::call, Type::unit, 1, {second}});
    const auto loaded = f.emit(0, {Kind::load, Type::i64, 0, {other}});
    const auto result = probes::emit(f, 0, Type::i64, 0, {loaded, initial});
    f.emit(0, {Kind::store, Type::unit, 0, {global, result}});
    probes::emit(f, 0, Type::unit, 1, {result});
    const auto old = f.emit(0, {Kind::load, Type::i64, 0, {first}});
    f.ret(0, f.compute(0, Op::ADD, Type::i64, {old, result}));
    auto& g = m.functions.emplace_back("bump");
    const Id ptr = g.parameter(0, Type::pointer);
    const Id cell = g.emit(0, {Kind::load, Type::i64, 0, {ptr}});
    const Id inc = g.compute(0, Op::ADD, Type::i64, {cell, g.constant(0, 1)});
    g.emit(0, {Kind::store, Type::unit, 0, {ptr, inc}});
    g.ret(0);
    Word traced{};
    vm::Machine machine(lower(m, mode), {},
                        {
                            probes::handler(2, 5,
                                            [](auto a, auto b) {
                                                b[0] = a[0] + a[1];
                                                return true;
                                            }),
                            probes::handler(1, 1,
                                            [&](auto a, auto) {
                                                traced = a[0];
                                                return true;
                                            }),
                        });
    CHECK(machine.execute() && machine.entryFrame()[0] == 61 && traced == 52 &&
          machine.memory()[adventure::vm::globalBase] == 52);
    CHECK(machine.execute() && machine.entryFrame()[0] == 147 && traced == 95 &&
          machine.memory()[adventure::vm::globalBase] == 95);
}

void branchBits() {
    using enum Type;
    {
        Module m;
        auto& f = m.functions.emplace_back("address", u64);
        f.locals = 1;
        Id local = f.emit(0, {Kind::local, pointer, 0});
        Id cast = f.compute(0, Op::MOV, pointer, {local});
        Id hit = f.addBlock(), miss = f.addBlock();
        f.branch(0, cast, {hit}, {miss});
        f.ret(hit, f.constant(hit, 7, u64));
        f.ret(miss, f.constant(miss, 0, u64));
        vm::Machine machine(lower(m));
        CHECK(machine.execute() && machine.entryFrame()[0] == 7);
    }
    for (bool shared : {false, true}) {
        for (bool compare : {false, true}) {
            Module m;
            auto& f = m.functions.emplace_back("truth", u64);
            Id x = f.parameter(0, u64);
            Id input = compare ? f.compute(0, Op::ULT, mask, {x, f.constant(0, 3, u64)}) : x;
            Id negated = f.compute(0, Op::NEG, i64, {input});
            Id copy = f.compute(0, Op::MOV, u64, {negated});
            Id hit = f.addBlock(), miss = f.addBlock();
            f.branch(0, copy, {hit}, {miss});
            f.ret(hit, shared ? copy : f.constant(hit, 1, u64));
            f.ret(miss, f.constant(miss, 3, u64));
            auto optimized = lower(m);
            if (!shared) {
                CHECK(vm::isConditionalJump(optimized.code.front().op));
                CHECK(optimized.functions[0].slots == 2);
            }
            vm::Machine plain(lower(m, false)), fast(optimized);
            for (Word value : {Word{0}, Word{1}, ~Word{0}, Word{1} << 63}) {
                plain.entryFrame()[1] = fast.entryFrame()[1] = value;
                CHECK(plain.execute() && fast.execute());
                CHECK(plain.entryFrame()[0] == fast.entryFrame()[0]);
            }
        }
    }
}

void compareJumps() {
    using enum Type;
    constexpr Word values[]{0, 1, Word{1} << 63, ~Word{0}, 0x7ff8000000000001ULL};
    for (auto op : {Op::EQ, Op::NE, Op::ULT, Op::SLT, Op::ULE, Op::SLE, Op::FLT, Op::FLE, Op::FEQ}) {
        const bool fp = op == Op::FLT || op == Op::FLE || op == Op::FEQ;
        for (bool copies : {false, true}) {
            Module m;
            auto& f = m.functions.emplace_back("jump", u64);
            Id x = f.parameter(0, fp ? f64 : u64), y = f.parameter(0, fp ? f64 : u64);
            Id yes = f.constant(0, 17, u64), no = f.constant(0, 23, u64);
            Id cond = f.compute(0, op, mask, {x, y});
            Id hit = f.addBlock();
            if (copies) {
                f.branch(0, cond, {hit, {yes}}, {hit, {no}});
                f.ret(hit, f.parameter(hit, u64));
            } else {
                Id miss = f.addBlock();
                f.branch(0, cond, {hit}, {miss});
                f.ret(hit, yes);
                f.ret(miss, no);
            }
            auto plain = lower(m, false), code = lower(m);
            CHECK(plain.extensions == 0);
            CHECK(code.extensions == (fp ? vm::floatBranch : vm::compareBranch));
            CHECK(vm::isConditionalJump(code.code.front().op));
            // Only the return cell, two inputs and (if present) the
            // join parameter. The branch itself requires no slot.
            CHECK(code.functions[0].slots <= 3u + copies);
            vm::Machine machine(code);
            for (auto a : values) {
                for (auto b : values) {
                    auto frame = machine.entryFrame();
                    frame[1] = a;
                    frame[2] = b;
                    CHECK(machine.execute());
                    CHECK(frame[0] == (*vm::evaluate(op, a, b) ? 17 : 23));
                }
            }
        }
    }
    // Comparing against zero needs no extension. The mask itself must
    // still be available if an edge also consumes it.
    for (bool shared : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("zero", mask);
        Id x = f.parameter(0, i64), zero = f.constant(0, 0);
        Id yes = f.constant(0, ~Word{0}, mask), no = f.constant(0, 0, mask);
        Id test = f.compute(0, Op::EQ, mask, {zero, x});
        Id done = f.addBlock();
        f.branch(0, test, {done, {shared ? test : yes}}, {done, {no}});
        f.ret(done, f.parameter(done, mask));
        auto p = lower(m);
        CHECK(!p.extensions);
        CHECK((p.code[0].op == Op::EQ) == shared);
        vm::Machine machine(p);
        for (Word arg : values) {
            machine.entryFrame()[1] = arg;
            CHECK(machine.execute() && machine.entryFrame()[0] == (arg ? 0 : ~Word{0}));
        }
    }
}

void extensions(Lowering mode) {
    Module m;
    auto& f = m.functions.emplace_back("extensions", Type::i64);
    const auto fp = f.constant(0, std::bit_cast<Word>(-4.0), Type::f64);
    const auto pos = f.compute(0, Op::FABS, Type::f64, {fp});
    const auto root = f.compute(0, Op::FSQRT, Type::f64, {pos});
    const auto n = f.compute(0, Op::F2I, Type::i64, {root});
    const auto a = f.constant(0, 6);
    const auto bits = f.compute(0, Op::LOP3, Type::i64, {n, a, a}, 0xf0);
    f.ret(0, f.compute(0, Op::BFE, Type::i64, {bits}, vm::bitField(0, 2)));
    const auto p = lower(m, mode);
    CHECK(p.extensions == (vm::compound | vm::numeric | vm::squareRoot | vm::bitOps));
    vm::Machine machine(p);
    CHECK(machine.execute() && machine.entryFrame()[0] == 2);
}

void faults(Lowering mode) {
    for (Word address : {Word(0), Word(1) << 32, ~Word(0)}) {
        Module m;
        auto& f = m.functions.emplace_back("bad_ptr");
        const auto ptr = f.constant(0, address, Type::pointer);
        f.emit(0, {Kind::store, Type::unit, 0, {ptr, f.constant(0, 17)}});
        f.ret(0);
        vm::Machine machine(lower(m, mode));
        CHECK(machine.execute().fault == vm::Fault::address);
    }
    Module m;
    auto& f = m.functions.emplace_back("halt");
    const auto code = f.constant(0, ~Word(0));
    f.blocks.front().end = {End::trap, code};
    auto r = vm::Machine(lower(m, mode)).execute();
    CHECK(r.fault == vm::Fault::trap && r.trapCode == ~Word(0));
}

void rotatedLoop() {
    enum class Test { count, compare, stop, copy };
    for (auto test : {Test::count, Test::compare, Test::stop, Test::copy}) {
        Module m;
        m.globals = {999};
        auto& f = m.functions.emplace_back("guarded loop", Type::u64);
        Id header = f.addBlock(), body = f.addBlock(), done = f.addBlock();
        Id n = f.parameter(0, Type::u64), divisor = f.parameter(0, Type::u64);
        Id one = f.constant(0, 1, Type::u64), zero = f.constant(0, 0, Type::u64);
        Id trace = f.emit(header, {Kind::global, Type::pointer, 1});
        Id i = f.parameter(header, Type::u64), sum = f.parameter(header, Type::u64);
        if (test == Test::stop)
            f.jump(0, header, {n, zero, f.compute(0, Op::EQ, Type::mask, {n, zero})});
        else
            f.jump(0, header, {n, zero});
        if (test == Test::compare)
            f.branch(header, f.compute(header, Op::EQ, Type::mask, {i, zero}), {done}, {body});
        else if (test == Test::stop)
            f.branch(header, f.parameter(header, Type::mask), {done}, {body});
        else if (test == Test::copy)
            f.branch(header, i, {body}, {done, {one}});
        else
            f.branch(header, i, {body}, {done});
        f.emit(body, {Kind::store, Type::unit, 0, {trace, i}});
        Id term = f.compute(body, Op::UDIV, Type::u64, {i, divisor});
        Id total = f.compute(body, Op::ADD, Type::u64, {sum, term});
        Id next = f.compute(body, Op::SUB, Type::u64, {i, one});
        if (test == Test::stop)
            f.jump(body, header, {next, total, f.compute(body, Op::EQ, Type::mask, {next, zero})});
        else
            f.jump(body, header, {next, total});
        if (test == Test::copy)
            f.ret(done, f.compute(done, Op::ADD, Type::u64, {sum, f.parameter(done, Type::u64)}));
        else
            f.ret(done, sum);
        auto plain = lower(m, false), optimized = lower(m);
        // The first branch can also jump to the exit edge's copies.
        CHECK(std::ranges::count(optimized.code, Op::JMP, &vm::Instruction::op) == 0);
        auto op = test == Test::stop ? Op::JNZ : Op::JZ;
        auto jump = std::ranges::find(optimized.code, op, &vm::Instruction::op);
        CHECK(jump != optimized.code.end());
        CHECK(jump->extra > std::size_t(jump - optimized.code.begin()));
        CHECK(optimized.code.size() < plain.code.size());
        for (auto* program : {&plain, &optimized}) {
            vm::Machine machine(*program);
            auto frame = machine.entryFrame();
            Word extra = test == Test::copy;
            CHECK(machine.execute() && frame[0] == extra &&
                  machine.memory()[adventure::vm::globalBase] == 999);
            frame[1] = 6;
            vm::Machine fault(*program);
            fault.entryFrame()[1] = 6;
            CHECK(fault.execute().fault == vm::Fault::divideByZero && fault.memory()[vm::globalBase] == 6);
            frame[2] = 2;
            CHECK(machine.execute() && frame[0] == 9 + extra &&
                  machine.memory()[adventure::vm::globalBase] == 1);
        }
    }
}

// Branches can consume an indirect operand without a separate load.
// Replacing a jump to this test must preserve its first address check.
void indirectLoopTest() {
    using enum Type;
    for (auto op : {Op::EQ, Op::NE, Op::SLT, Op::SLE, Op::ULT, Op::ULE}) {
        Module m;
        m.globals = {1};
        auto& f = m.functions.emplace_back("indirect bound", u64);
        Id start = f.parameter(0, u64), ptr = f.parameter(0, pointer);
        Id header = f.addBlock(), body = f.addBlock(), done = f.addBlock();
        Id zero = f.constant(0, 0, u64), one = f.constant(0, 1, u64);
        Id stop = f.constant(0, op == Op::NE ? 1 : 2, u64);
        f.jump(0, header, {start, zero});
        Id i = f.parameter(header, u64), count = f.parameter(header, u64);
        Id limit = f.emit(header, {Kind::load, u64, 0, {ptr}});
        f.branch(header, f.compute(header, op, mask, {i, limit}), {body}, {done});
        f.jump(body, header, {stop, f.compute(body, Op::ADD, u64, {count, one})});
        f.ret(done, count);
        auto direct = lower(m, false), optimized = lower(m);
        CHECK(std::ranges::count(optimized.code, Op::JMP, &vm::Instruction::op) == 0);
        for (auto p : {&direct, &optimized}) {
            vm::Machine invalid(*p);
            invalid.entryFrame()[2] = ~Word{0};
            CHECK(invalid.execute().fault == vm::Fault::address);
            for (Word x : {Word{0}, Word{1}, Word{2}, ~Word{0}}) {
                vm::Machine machine(*p);
                machine.entryFrame()[1] = x;
                machine.entryFrame()[2] = vm::globalBase;
                const bool expected = op == Op::EQ    ? x == 1
                                      : op == Op::NE  ? x != 1
                                      : op == Op::SLT ? std::bit_cast<std::int64_t>(x) < 1
                                      : op == Op::SLE ? std::bit_cast<std::int64_t>(x) <= 1
                                      : op == Op::ULT ? x < 1
                                                      : x <= 1;
                CHECK(machine.execute() && machine.entryFrame()[0] == Word(expected));
            }
        }
    }
}

// One path continues immediately and another can leave with a new
// accumulator. DFS can put the exit code between the body and the latch.
void splitLoopExit() {
    using enum Type;
    for (bool tested : {false, true}) {
        Module m;
        m.globals = {0};
        auto& f = m.functions.emplace_back("split loop", u64);
        const Id skip = f.parameter(0, u64), stop = f.parameter(0, u64);
        const Id zero = f.constant(0, 0, u64), one = f.constant(0, 1, u64);
        const Id bound = f.constant(0, 8, u64), trace = f.emit(0, {Kind::global, pointer, 1});
        const Id head = f.addBlock(), body = f.addBlock(), step = f.addBlock();
        const Id add = f.addBlock(), latch = f.addBlock(), exit = f.addBlock();
        f.jump(0, head, {zero, zero});
        const Id i = f.parameter(head, u64), sum = f.parameter(head, u64);
        if (tested) f.emit(head, {Kind::store, unit, 0, {trace, i}});
        f.branch(head, f.compute(head, Op::ULT, mask, {i, bound}), {body}, {exit, {sum}});
        f.branch(body, f.compute(body, Op::AND, u64, {skip, i}), {latch, {sum}}, {step});
        const Id total = f.compute(step, Op::ADD, u64, {sum, i});
        f.branch(step, f.compute(step, Op::EQ, mask, {stop, i}), {exit, {total}}, {add});
        f.jump(add, latch, {f.compute(add, Op::ADD, u64, {total, one})});
        const Id carried = f.parameter(latch, u64);
        f.jump(latch, head, {f.compute(latch, Op::ADD, u64, {i, one}), carried});
        const Id result = f.parameter(exit, u64);
        const Id last = f.emit(exit, {Kind::load, u64, 0, {trace}});
        f.ret(exit, f.compute(exit, Op::IMAD, u64, {result, bound, last}));
        const CFG cfg(f);
        CHECK(cfg.position[body] < cfg.position[exit] && cfg.position[exit] < cfg.position[latch]);
        vm::Machine plain(lower(m, false)), optimized(lower(m));
        for (Word bits = 0; bits < 8; ++bits) {
            for (Word end = 0; end <= 8; ++end) {
                Word expected = 0, j = 0;
                for (; j < 8; ++j) {
                    if (j & bits) continue;
                    expected += j;
                    if (j == end) break;
                    ++expected;
                }
                for (auto machine : {&plain, &optimized}) {
                    machine->entryFrame()[1] = bits;
                    machine->entryFrame()[2] = end;
                    CHECK(machine->execute());
                    CHECK(machine->entryFrame()[0] == expected * 8 + (tested ? j : 0));
                }
            }
        }
    }
}

// RPO can put the inner loop's latch after the outer latch. Both
// loops should fall through from their bodies into the next test.
void nestedLoops() {
    using enum Type;
    for (bool invertOuter : {false, true}) {
        for (bool invertInner : {false, true}) {
            Module m;
            auto& f = m.functions.emplace_back("nested", u64);
            Id n = f.parameter(0, u64), offset = f.parameter(0, u64);
            Id one = f.constant(0, 1, u64), zero = f.constant(0, 0, u64);
            Id outer = f.addBlock(), start = f.addBlock(), inner = f.addBlock();
            Id step = f.addBlock(), latch = f.addBlock(), done = f.addBlock();
            f.jump(0, outer, {n, zero});
            auto test = [&](Id b, bool invert, Id value, Id body, Id exit) {
                if (invert)
                    f.branch(b, f.compute(b, Op::EQ, mask, {value, zero}), {exit}, {body});
                else
                    f.branch(b, value, {body}, {exit});
            };
            Id i = f.parameter(outer, u64), acc = f.parameter(outer, u64);
            test(outer, invertOuter, i, start, done);
            Id bound = f.compute(start, Op::ADD, u64, {offset, i});
            f.jump(start, inner, {bound, acc});
            Id j = f.parameter(inner, u64), sum = f.parameter(inner, u64);
            test(inner, invertInner, j, step, latch);
            Id term = f.compute(step, Op::XOR, u64, {i, j});
            Id total = f.compute(step, Op::ADD, u64, {sum, term});
            Id next = f.compute(step, Op::SUB, u64, {j, one});
            f.jump(step, inner, {next, total});
            f.jump(latch, outer, {f.compute(latch, Op::SUB, u64, {i, one}), sum});
            f.ret(done, acc);

            auto p = lower(m);
            CHECK(std::ranges::count(p.code, Op::JMP, &vm::Instruction::op) == 0);
            vm::Machine plain(lower(m, false)), optimized(p);
            for (Word x : {0u, 1u, 6u}) {
                for (Word y : {~Word{0}, Word{0}, Word{1}, Word{5}}) {
                    Word expected = 0;
                    for (Word a = x; a; --a)
                        for (Word b = a + y; b; --b)
                            expected += a ^ b;
                    for (auto machine : {&plain, &optimized}) {
                        auto frame = machine->entryFrame();
                        frame[1] = x;
                        frame[2] = y;
                        CHECK(machine->execute() && frame[0] == expected);
                    }
                }
            }
        }
    }
}

// The middle switch arm is a loop. RPO puts another arm between its
// latch and the shared return, and its entry edge is not a fallthrough.
void sharedLoopReturn() {
    using enum Type;
    for (bool invert : {false, true}) {
        for (bool cleanup : {false, true}) {
            Module m;
            m.globals = {0};
            auto& f = m.functions.emplace_back("shared return");
            const Id tag = f.parameter(0, u64), count = f.parameter(0, u64);
            const Id zero = f.constant(0, 0, u64), one = f.constant(0, 1, u64);
            const Id out = f.emit(0, {Kind::global, pointer, 1});
            const Id first = f.addBlock(), dispatch = f.addBlock(), other = f.addBlock();
            const Id head = f.addBlock(), body = f.addBlock(), done = f.addBlock();
            f.branch(0, f.compute(0, Op::EQ, mask, {tag, zero}), {first}, {dispatch});
            f.branch(dispatch, f.compute(dispatch, Op::EQ, mask, {tag, one}), {head, {count}}, {other});
            f.emit(first, {Kind::store, unit, 0, {out, f.constant(first, 11, u64)}});
            f.jump(first, done);
            f.emit(other, {Kind::store, unit, 0, {out, f.constant(other, 22, u64)}});
            f.jump(other, done);
            const Id i = f.parameter(head, u64);
            if (invert)
                f.branch(head, f.compute(head, Op::EQ, mask, {i, zero}), {done}, {body});
            else
                f.branch(head, i, {body}, {done});
            const auto add = [&](Id b, Id value) {
                const Id old = f.emit(b, {Kind::load, u64, 0, {out}});
                f.emit(b, {Kind::store, unit, 0, {out, f.compute(b, Op::ADD, u64, {old, value})}});
            };
            add(body, i);
            f.jump(body, head, {f.compute(body, Op::SUB, u64, {i, one})});
            if (cleanup) add(done, one);
            f.ret(done);
            const auto p = lower(m);
            if (!cleanup) {
                for (Index pc = 0; pc < p.code.size(); ++pc)
                    CHECK(p.code[pc].op != Op::JMP || p.code[pc].extra > pc);
            }
            for (Word choice : {0, 1, 2}) {
                for (Word n : {0, 1, 7}) {
                    vm::Machine machine(p);
                    machine.entryFrame()[0] = choice;
                    machine.entryFrame()[1] = n;
                    const Word sum = choice == 0 ? 11 : choice == 1 ? n * (n + 1) / 2 : 22;
                    CHECK(machine.execute() && machine.memory()[vm::globalBase] == sum + cleanup);
                }
            }
        }
    }
}

void initialTest() {
    using enum Type;
    enum class Test { enter, inverted, skip, visible, effect, fault };
    for (auto test : {Test::enter, Test::inverted, Test::skip, Test::visible, Test::effect, Test::fault}) {
        Module m;
        m.globals = {0};
        auto& f = m.functions.emplace_back("known first trip", u64);
        const Id head = f.addBlock(), body = f.addBlock(), done = f.addBlock();
        const Id zero = f.constant(0, 0, u64), one = f.constant(0, 1, u64);
        const Id counter = f.emit(0, {Kind::global, pointer, 1});
        f.jump(0, head, {zero, zero});
        const Id i = f.parameter(head, u64), sum = f.parameter(head, u64);
        const Id limit = f.constant(head, test == Test::skip ? 0 : 4, u64);
        if (test == Test::effect) {
            const Id old = f.emit(head, {Kind::load, u64, 0, {counter}});
            const Id next = f.compute(head, Op::ADD, u64, {old, one});
            f.emit(head, {Kind::store, unit, 0, {counter, next}});
        }
        if (test == Test::fault) f.compute(head, Op::UDIV, u64, {limit, i});
        const bool inverted = test == Test::inverted;
        const Id more = inverted ? f.compute(head, Op::ULE, mask, {limit, i})
                                 : f.compute(head, Op::ULT, mask, {i, limit});
        f.branch(head, more, {inverted ? done : body}, {inverted ? body : done});
        const Id next = f.compute(body, Op::ADD, u64, {i, one});
        const Id add = test == Test::visible ? more : next;
        f.jump(body, head, {next, f.compute(body, Op::ADD, u64, {sum, add})});
        f.ret(done, sum);
        for (bool optimize : {false, true}) {
            auto p = lower(m, optimize);
            if (optimize && (test == Test::enter || inverted))
                CHECK(std::ranges::count(p.code, Op::JMP, &vm::Instruction::op) == 0);
            vm::Machine machine(p);
            const auto result = machine.execute();
            if (test == Test::fault) {
                CHECK(result.fault == vm::Fault::divideByZero);
                continue;
            }
            CHECK(result && machine.memory()[adventure::vm::globalBase] == (test == Test::effect ? 5u : 0u));
            CHECK(machine.entryFrame()[0] == (test == Test::skip      ? 0
                                              : test == Test::visible ? Word(-4)
                                                                      : 10));
        }
    }
}

void frameOffsets() {
    Module m;
    auto& f = m.functions.emplace_back("aliased fields", Type::u64);
    f.locals = 4;
    Id x = f.parameter(0, Type::u64);
    Id base = f.emit(0, {Kind::local, Type::pointer, 2});
    Id last = f.compute(0, Op::ADD, Type::pointer, {f.constant(0, 1), base});
    Id copy = f.compute(0, Op::MOV, Type::pointer, {last});
    Id ptr = f.compute(0, Op::SUB, Type::pointer, {copy, f.constant(0, 2)});
    Id alias = f.compute(0, Op::ADD, Type::pointer, {last, f.constant(0, -Word(2))});
    f.emit(0, {Kind::store, Type::unit, 0, {ptr, x}});
    // The callee needs the actual address. Direct loads using the other
    // equivalent expression must observe its write.
    f.emit(0, {Kind::call, Type::unit, 1, {alias}});
    f.ret(0, f.emit(0, {Kind::load, Type::u64, 0, {ptr}}));
    auto& g = m.functions.emplace_back("increment");
    Id p = g.parameter(0, Type::pointer), one = g.constant(0, 1);
    Id v = g.emit(0, {Kind::load, Type::u64, 0, {p}});
    Id incremented = g.compute(0, Op::ADD, Type::u64, {v, one});
    g.emit(0, {Kind::store, Type::unit, 0, {p, incremented}});
    g.ret(0);
    for (bool optimize : {false, true}) {
        auto program = lower(m, optimize);
        if (optimize) {
            CHECK(std::ranges::count(program.code, Op::LEA, &vm::Instruction::op) == 1);
            CHECK(std::ranges::count(program.code, Op::ADD, &vm::Instruction::op) == 1);
            CHECK(std::ranges::count(program.code, Op::SUB, &vm::Instruction::op) == 0);
        }
        vm::Machine machine(program);
        machine.entryFrame()[1] = 62;
        CHECK(machine.execute() && machine.entryFrame()[0] == 63 && machine.entryFrame()[3] == 63);
    }
    Module invalid;
    auto& bad = invalid.functions.emplace_back("offset too large", Type::u64);
    bad.locals = 2;
    Id start = bad.emit(0, {Kind::local, Type::pointer, 0});
    Id invalidPointer = bad.compute(0, Op::ADD, Type::pointer, {start, bad.constant(0, Word(1) << 32)});
    bad.ret(0, bad.emit(0, {Kind::load, Type::u64, 0, {invalidPointer}}));
    CHECK(vm::Machine(lower(invalid)).execute().fault == vm::Fault::address);
}

void relocatedOffsets() {
    using enum Type;
    Module m;
    m.globals = {10, 20, 30};
    auto& f = m.functions.emplace_back("global offsets", u64);
    const Id base = f.emit(0, {Kind::global, pointer, 1});
    const Id one = f.constant(0, 1);
    const Id last = f.compute(0, Op::ADD, pointer, {f.constant(0, 2), base});
    const Id copy = f.compute(0, Op::MOV, pointer, {last});
    const Id ptr = f.compute(0, Op::SUB, pointer, {copy, one});
    const Id value = f.emit(0, {Kind::load, u64, 0, {ptr}});
    const Id literal = f.constant(0, addr(2), pointer);
    f.emit(0, {Kind::store, unit, 0, {literal, f.constant(0, 22, u64)}});
    const Id updated = f.emit(0, {Kind::load, u64, 0, {ptr}});
    f.ret(0, f.compute(0, Op::ADD, u64, {value, updated}));
    for (bool optimize : {false, true}) {
        const auto program = lower(m, optimize);
        if (optimize) {
            CHECK(program.code.size() == 4);
            CHECK(program.code[0].op == Op::MOV && program.code[0].mode(1) == vm::Mode::absolute);
            CHECK(program.code[1].op == Op::MOV && program.code[1].mode(0) == vm::Mode::absolute);
            CHECK(program.code[2].op == Op::ADD && program.code[2].mode(2) == vm::Mode::absolute);
        }
        vm::Machine machine(program);
        CHECK(machine.execute() && machine.entryFrame()[0] == 42 && machine.memory()[addr(2)] == 22);
    }

    // Only metadata and the relocated global segment are guaranteed to
    // exist. Other literals must be checked at the original point of use.
    for (Word target : {Word(0), Word(4096), Word(1) << 32, ~Word(0)}) {
        Module dynamic;
        dynamic.globals = {0};
        auto& g = dynamic.functions.emplace_back("dynamic limit", u64);
        const Id start = g.emit(0, {Kind::global, pointer, 1});
        const Id offset = g.constant(0, target - addr(1), u64);
        const Id at = g.compute(0, Op::ADD, pointer, {start, offset});
        const Id marker = g.constant(0, 17, u64);
        g.emit(0, {Kind::store, unit, 0, {start, marker}});
        g.emit(0, {Kind::store, unit, 0, {at, marker}});
        g.ret(0, g.emit(0, {Kind::load, u64, 0, {at}}));
        for (bool optimize : {false, true}) {
            const auto program = lower(dynamic, optimize);
            for (unsigned words : {4096u, 8192u}) {
                vm::Options options;
                options.words = words;
                vm::Machine machine(program, options);
                auto result = machine.execute();
                CHECK(machine.memory()[addr(1)] == 17);
                if (target && target < words)
                    CHECK(result && machine.entryFrame()[0] == 17 && machine.memory()[target] == 17);
                else
                    CHECK(result.fault == vm::Fault::address);
            }
        }
    }
}

void fusedAccesses() {
    enum class Target { direct, other, same };
    for (auto target : {Target::direct, Target::other, Target::same}) {
        Module m;
        m.globals = {77};
        auto& f = m.functions.emplace_back("fault order");
        Id read = f.parameter(0, Type::pointer), divisor = f.parameter(0, Type::u64);
        Id write = f.parameter(0, Type::pointer);
        Id address = f.emit(0, {Kind::global, Type::pointer, 1});
        Id value = f.emit(0, {Kind::load, Type::u64, 0, {read}});
        Id quotient = f.compute(0, Op::UDIV, Type::u64, {value, divisor});
        Id dest = target == Target::direct ? address : target == Target::same ? read : write;
        f.emit(0, {Kind::store, Type::unit, 0, {dest, quotient}});
        f.ret(0);
        for (bool optimize : {false, true}) {
            auto program = lower(m, optimize);
            if (optimize) {
                CHECK(program.code.front().op == Op::UDIV);
                CHECK(program.code.front().mode(1) == vm::Mode::indirect);
                CHECK(program.code.size() == (target == Target::other ? 3u : 2u));
            }
            CHECK(vm::Machine(program).execute().fault == vm::Fault::address);
            vm::Machine zero(program);
            zero.entryFrame()[0] = addr(1);
            CHECK(zero.execute().fault == vm::Fault::divideByZero && zero.memory()[addr(1)] == 77);
            if (target == Target::other) {
                vm::Machine bad(program);
                bad.entryFrame()[0] = addr(1);
                bad.entryFrame()[1] = 7;
                CHECK(bad.execute().fault == vm::Fault::address && bad.memory()[addr(1)] == 77);
            }
            vm::Machine machine(program);
            auto frame = machine.entryFrame();
            frame[0] = frame[2] = addr(1);
            frame[1] = 7;
            CHECK(machine.execute() && machine.memory()[adventure::vm::globalBase] == 11);
        }
    }

    // Both SEL sources must be checked. Its false value is an invalid
    // constant dereference, even when the condition is true.
    Module m;
    auto& f = m.functions.emplace_back("unselected read", Type::u64);
    Id yes = f.constant(0, 7, Type::u64), bad = f.constant(0, 0, Type::pointer);
    Id value = f.emit(0, {Kind::load, Type::u64, 0, {bad}});
    f.ret(0, f.compute(0, Op::SEL, Type::u64, {yes, yes, value}));
    CHECK(vm::Machine(lower(m)).execute().fault == vm::Fault::address);
}

void operandReads() {
    using enum Type;
    for (bool copy : {false, true}) {
        Module m;
        m.globals = {3, 5, 7};
        auto& f = m.functions.emplace_back("checked update");
        const Id x = f.parameter(0, pointer), y = f.parameter(0, pointer), z = f.parameter(0, pointer);
        auto load = [&](Id p) { return f.emit(0, {Kind::load, u64, 0, {p}}); };
        // A self-copy still checks the pointer. The IMAD reads every
        // source before updating x, even if y or z aliases it.
        const Id result = copy ? f.compute(0, Op::MOV, u64, {load(x)})
                               : f.compute(0, Op::IMAD, u64, {load(x), load(y), load(z)});
        f.emit(0, {Kind::store, unit, 0, {x, result}});
        f.ret(0);
        for (bool optimize : {false, true}) {
            const auto p = lower(m, optimize);
            if (optimize && !copy) {
                CHECK(p.code.size() == 2 && p.code.front().op == Op::IMAD);
                for (unsigned i = 0; i < 4; ++i)
                    CHECK(p.code.front().mode(i) == vm::Mode::indirect);
            }
            const std::array<Word, 5> addresses{0, 1, 2, 3, ~Word{}};
            for (Word a : addresses)
                for (Word b : addresses)
                    for (Word c : addresses) {
                        vm::Machine machine(p);
                        auto frame = machine.entryFrame();
                        frame[0] = addr(a);
                        frame[1] = addr(b);
                        frame[2] = addr(c);
                        auto expected = m.globals;
                        auto valid = [](Word w) { return w && w <= 3; };
                        if (!valid(a) || (!copy && (!valid(b) || !valid(c)))) {
                            CHECK(machine.execute().fault == vm::Fault::address);
                        } else {
                            CHECK(machine.execute());
                            if (!copy) expected[a - 1] = expected[a - 1] * expected[b - 1] + expected[c - 1];
                        }
                        CHECK(std::ranges::equal(expected, machine.memory().subspan(vm::globalBase, 3)));
                    }
        }
    }
}

// Each indirection below reads a pointer held in a fixed cell. The
// pointer itself needs no temporary. The intervening store, when present,
// has to remain between the two dynamic reads even on a faulting path.
void referenceInputs() {
    using enum Type;
    for (bool overwrite : {false, true}) {
        Module m;
        m.globals = {0, 0, 7, 13};
        auto& f = m.functions.emplace_back("two references", u64);
        const Id a = f.parameter(0, pointer), b = f.parameter(0, pointer);
        const Id left = f.emit(0, {Kind::global, pointer, 1});
        const Id right = f.emit(0, {Kind::global, pointer, 2});
        auto read = [&](Id address) {
            const Id p = f.emit(0, {Kind::load, pointer, 0, {address}});
            return f.emit(0, {Kind::load, u64, 0, {p}});
        };
        f.emit(0, {Kind::store, unit, 0, {left, a}});
        f.emit(0, {Kind::store, unit, 0, {right, b}});
        const Id x = read(left);
        if (overwrite) f.emit(0, {Kind::store, unit, 0, {left, f.constant(0, 37, u64)}});
        const Id factor = f.constant(0, 10, u64), y = read(right);
        f.ret(0, f.compute(0, Op::IMAD, u64, {x, factor, y}));
        for (bool optimize : {false, true}) {
            const auto p = lower(m, optimize);
            if (optimize && !overwrite) {
                const auto it = std::ranges::find(p.code, Op::IMAD, &vm::Instruction::op);
                CHECK(it != p.code.end() && it->mode(1) == vm::Mode::indirectAbsolute &&
                      it->mode(3) == vm::Mode::indirectAbsolute);
            }
            const std::array<Word, 6> addresses{0, 1, 2, 3, 4, ~Word{}};
            for (Word i : addresses)
                for (Word j : addresses) {
                    vm::Machine machine(p);
                    machine.entryFrame()[1] = addr(i);
                    machine.entryFrame()[2] = addr(j);
                    std::array<Word, 5> memory{0, addr(i), addr(j), 7, 13};
                    const auto result = machine.execute();
                    if (i && i <= 4) {
                        Word first = memory[i];
                        if (overwrite) memory[1] = 37;
                        if (j && j <= 4)
                            CHECK(result && machine.entryFrame()[0] == first * 10 + memory[j]);
                        else
                            CHECK(result.fault == vm::Fault::address);
                    } else {
                        CHECK(result.fault == vm::Fault::address);
                    }
                    CHECK(machine.memory()[adventure::vm::globalBase] == memory[1] &&
                          machine.memory()[adventure::vm::globalBase + 1] == memory[2]);
                }
        }
    }
}

// Store a single-use computation through an arbitrary pointer. Computing
// the address early must not overwrite a live operand or hide division by zero.
void indirectCopies() {
    using enum Type;
    enum class Proof { none, source, destination, dominates, oneArm };
    for (auto proof : {Proof::none, Proof::source, Proof::destination, Proof::dominates, Proof::oneArm}) {
        for (bool self : {false, true}) {
            Module m;
            m.globals = {19, 23};
            auto& f = m.functions.emplace_back("indirect copy", unit);
            const Id src = f.parameter(0, pointer);
            const Id other = f.parameter(0, pointer);
            const Id guard = f.parameter(0, u64);
            const Id dst = self ? src : other;
            Id b = 0;
            if (proof == Proof::source || proof == Proof::dominates)
                f.emit(b, {Kind::load, u64, 0, {src}});
            if (proof == Proof::destination)
                f.emit(b, {Kind::store, unit, 0, {dst, f.constant(b, 31, u64)}});
            if (proof == Proof::dominates || proof == Proof::oneArm) {
                const Id arm = f.addBlock(), join = f.addBlock();
                f.branch(b, guard, {arm}, {join});
                if (proof == Proof::oneArm) f.emit(arm, {Kind::load, u64, 0, {src}});
                f.jump(arm, join);
                b = join;
            }
            const Id value = f.emit(b, {Kind::load, u64, 0, {src}});
            f.emit(b, {Kind::store, unit, 0, {dst, value}});
            f.ret(b);
            for (bool optimize : {false, true}) {
                const auto program = lower(m, optimize);
                const bool combined = std::ranges::any_of(program.code, [](const vm::Instruction& op) {
                    return op.op == Op::MOV && op.mode(0) == vm::Mode::indirect && op.mode(1) == vm::Mode::indirect;
                });
                CHECK(combined == (optimize && !self && proof != Proof::none && proof != Proof::oneArm));
                const std::array<Word, 4> addresses{0, 1, 2, ~Word{}};
                for (Word from : addresses) {
                    for (Word to : addresses) {
                        for (Word take : {0, 1}) {
                            vm::Machine machine(program);
                            auto frame = machine.entryFrame();
                            frame[0] = addr(from);
                            frame[1] = addr(to);
                            frame[2] = take;
                            const auto result = machine.execute();
                            const Word target = self ? from : to;
                            auto expected = m.globals;
                            const bool valid = target && target <= 2;
                            if (proof == Proof::destination && valid) expected[target - 1] = 31;
                            if (valid && from && from <= 2) {
                                CHECK(result);
                                expected[target - 1] = expected[from - 1];
                            } else {
                                CHECK(result.fault == vm::Fault::address);
                            }
                            CHECK(machine.memory()[addr(1)] == expected[0]);
                            CHECK(machine.memory()[addr(2)] == expected[1]);
                        }
                    }
                }
            }
        }
    }
}

void repeatedStores() {
    using enum Type;
    constexpr Word marker = 0x7ff80000ff000001ULL;
    for (auto kind : {Kind::global, Kind::local}) {
        Module m;
        m.globals.resize(10);
        auto& f = m.functions.emplace_back("fixed fill");
        if (kind == Kind::local) f.locals = 10;
        for (Index i = 10; i > 0; --i) {
            const Id cell = f.emit(0, {kind, pointer, kind == Kind::local ? i - 1 : i});
            const Id value = f.constant(0, marker, u64);
            f.emit(0, {Kind::store, unit, 0, {cell, value}});
        }
        f.ret(0);
        const auto p = lower(m);
        CHECK(p.extensions == vm::blockFill && p.code.size() == 3);
        CHECK(p.code[0].op == Op::FILL && p.code[0].extra == 8);
        CHECK(p.code[1].op == Op::FILL && p.code[1].extra == 2);
        vm::Machine machine(p);
        CHECK(machine.execute());
        const auto begin = vm::globalBase + (kind == Kind::local ? 10 : 0);
        for (Index i = 0; i < 10; ++i) CHECK(machine.memory()[begin + i] == marker);
    }

    // Exercise the two possible endpoint failures and 64-bit wraparound.
    // A partially executed sequence must leave exactly the same writes.
    constexpr Index words = 128;
    for (Index width = 2; width <= vm::maxFill; ++width) {
        enum class Order { endpoints, forward, backward, gap, mixed, reused };
        using enum Order;
        for (auto order : {endpoints, forward, backward, gap, mixed, reused}) {
            Module m;
            auto& f = m.functions.emplace_back("dynamic fill");
            const Id base = f.parameter(0, pointer);
            Id saved = none;
            for (Index i = 0; i < width; ++i) {
                Index offset = i ? width - i : 0;
                if (order == forward) offset = i;
                if (order == backward) offset = width - i - 1;
                if (order == gap && offset == 1) continue;
                Id dest = base;
                if (offset) {
                    Id delta = f.constant(0, offset, u64);
                    dest = i & 1 ? f.compute(0, Op::ADD, pointer, {base, delta})
                                 : f.compute(0, Op::ADD, pointer, {delta, base});
                }
                if (i == 1) saved = dest;
                const Id value = f.constant(0, order == mixed && i == 1 ? 17 : marker, u64);
                f.emit(0, {Kind::store, unit, 0, {dest, value}});
            }
            if (order == reused) f.emit(0, {Kind::store, unit, 0, {saved, f.constant(0, 13)}});
            f.ret(0);
            const auto current = lower(m), plain = lower(m, false);
            CHECK(!(plain.extensions & vm::blockFill));
            if (order == endpoints) {
                CHECK(current.code.size() == 3 && current.code[0].op == Op::MOV);
                CHECK(current.code[1].op == Op::FILL && current.code[1].extra == width);
            } else if (order != forward)
                CHECK(!(current.extensions & vm::blockFill));
            for (Index i = 0; i <= width; ++i) {
                for (Word target : {Word(words - i), Word(0) - i, Word(1)}) {
                    vm::Machine a(plain, {.words = words}), b(current, {.words = words});
                    a.entryFrame()[0] = b.entryFrame()[0] = target;
                    CHECK(a.execute().fault == b.execute().fault);
                    // Only 0..width and the last width cells are reachable.
                    // Cell 9 describes the different instruction counts.
                    CHECK(a.memory()[Index(vm::Metadata::codeSize)] == plain.code.size());
                    CHECK(b.memory()[Index(vm::Metadata::codeSize)] == current.code.size());
                    CHECK(std::ranges::equal(a.memory().first(width + 1), b.memory().first(width + 1)));
                    CHECK(std::ranges::equal(a.memory().last(width), b.memory().last(width)));
                }
            }
        }
    }
}

void indexedTransfers() {
    using enum Type;
    for (bool triple : {false, true}) {
        for (bool shared : {false, true}) {
            Module m;
            m.globals = {4, 5};
            auto& f = m.functions.emplace_back("transfer", u64);
            const Id base = f.parameter(0, pointer), offset = f.parameter(0, u64);
            const Id delta = f.parameter(0, u64);
            auto address = [&] {
                return triple ? f.compute(0, Op::IADD3, pointer, {base, offset, delta})
                              : f.compute(0, Op::ADD, pointer, {base, offset});
            };
            const Id dst = address();
            f.emit(0, {Kind::store, unit, 0, {dst, f.constant(0, 42, u64)}});
            const Id src = shared ? dst : address();
            f.ret(0, f.emit(0, {Kind::load, u64, 0, {src}}));
            const auto plain = lower(m, false), code = lower(m);
            const auto arithmetic = triple ? vm::Index(vm::compound) : 0u;
            CHECK(plain.extensions == arithmetic);
            if (shared) {
                CHECK(code.extensions == arithmetic);
                CHECK(code.code.front().op == (triple ? Op::IADD3 : Op::ADD));
            } else {
                CHECK(code.extensions == vm::indexedMemory);
                CHECK(code.code.size() == 3 && code.code[0].op == Op::STX && code.code[1].op == Op::LDX);
            }
            for (Word target : {Word(0), addr(1), addr(2), Word(8191), Word(8192), ~Word{}}) {
                for (Word step : {Word(0), Word(1) << 63, ~Word{}}) {
                    vm::Machine a(plain), b(code);
                    for (auto* vm : {&a, &b}) {
                        vm->entryFrame()[1] = target - step - (triple ? 11 : 0);
                        vm->entryFrame()[2] = step;
                        vm->entryFrame()[3] = 11;
                    }
                    const auto x = a.execute(), y = b.execute();
                    CHECK(x.fault == y.fault);
                    CHECK(a.memory()[addr(1)] == b.memory()[addr(1)]);
                    CHECK(a.memory()[addr(2)] == b.memory()[addr(2)]);
                    CHECK(a.memory().back() == b.memory().back());
                    if (target == 0 || target >= 8192)
                        CHECK(y.fault == vm::Fault::address);
                    else {
                        CHECK(y && a.entryFrame()[0] == 42 && b.entryFrame()[0] == 42);
                        CHECK(b.memory()[target] == 42);
                    }
                }
            }
        }
    }
}

void indexedStores() {
    using enum Type;
    for (bool indexed : {false, true}) {
        for (bool divide : {false, true}) {
            for (bool temps : {false, true}) {
                Module m;
                m.globals = {9, 17};
                auto& f = m.functions.emplace_back("fill", unit);
                Id target = f.parameter(0, pointer), x = f.parameter(0, u64), y = f.parameter(0, u64);
                const Id one = f.constant(0, 1, u64);
                if (temps) {
                    // One of these two slots is recycled for the address.
                    x = f.compute(0, Op::ADD, u64, {x, one});
                    y = f.compute(0, Op::MUL, u64, {y, y});
                }
                const Id value = f.compute(0, divide ? Op::UDIV : Op::XOR, u64, {x, y});
                if (indexed) target = f.compute(0, Op::ADD, pointer, {target, one});
                f.emit(0, {Kind::store, unit, 0, {target, value}});
                f.ret(0);
                for (bool optimize : {false, true}) {
                    const auto p = lower(m, optimize);
                    if (optimize && !divide && !temps) {
                        CHECK(p.code.at(indexed).op == Op::XOR);
                        CHECK(p.code.at(indexed).mode(0) == vm::Mode::indirect);
                    }
                    const std::array<Word, 4> addresses{0, 1, 2, ~Word{}};
                    for (Word dst : addresses)
                        for (Word divisor : {0, 3}) {
                            vm::Machine machine(p);
                            auto frame = machine.entryFrame();
                            frame[0] = addr(dst) - indexed;
                            frame[1] = 100;
                            frame[2] = divisor;
                            auto expected = m.globals;
                            const auto result = machine.execute();
                            if (divide && !divisor)
                                CHECK(result.fault == vm::Fault::divideByZero);
                            else if (!dst || dst > 2)
                                CHECK(result.fault == vm::Fault::address);
                            else {
                                const Word lhs = 100 + temps, rhs = temps ? divisor * divisor : divisor;
                                expected[dst - 1] = divide ? lhs / rhs : lhs ^ rhs;
                                CHECK(result);
                            }
                            CHECK(std::ranges::equal(expected, machine.memory().subspan(vm::globalBase, 2)));
                        }
                }
            }
        }
    }
}

void fixedInputs() {
    using enum Type;
    Module m;
    m.globals = {11, 23};
    auto& f = m.functions.emplace_back("three direct sources", u64);
    f.locals = 1;
    const Id slot = f.emit(0, {Kind::local, pointer});
    const Id left = f.emit(0, {Kind::global, pointer, 1});
    const Id right = f.emit(0, {Kind::global, pointer, 2});
    const Id target = f.parameter(0, pointer);
    auto load = [&](Id p) { return f.emit(0, {Kind::load, u64, 0, {p}}); };
    f.emit(0, {Kind::store, unit, 0, {slot, f.constant(0, 9, u64)}});
    const Id old = load(left);
    f.emit(0, {Kind::store, unit, 0, {target, f.constant(0, 7, u64)}});
    const Id sum = f.compute(0, Op::IMAD, u64, {load(left), load(slot), load(right)});
    f.ret(0, f.compute(0, Op::ADD, u64, {old, sum}));
    for (bool optimize : {false, true}) {
        const auto p = lower(m, optimize);
        if (optimize) {
            const auto it = std::ranges::find(p.code, Op::IMAD, &vm::Instruction::op);
            CHECK(it != p.code.end() && it->mode(1) == vm::Mode::absolute &&
                  it->mode(3) == vm::Mode::absolute);
            CHECK(it->mode(2) == vm::Mode::local && it->value[2] == 2);
        }
        for (Word address : {0, 1, 2, 5}) {
            vm::Machine machine(p);
            machine.entryFrame()[1] = addr(address);
            if (!address) {
                CHECK(machine.execute().fault == vm::Fault::address &&
                      machine.memory()[adventure::vm::globalBase] == 11);
                continue;
            }
            const auto expected =
                11 + (address == 1 ? 7 : 11) * (address == 5 ? 7 : 9) + (address == 2 ? 7 : 23);
            CHECK(machine.execute() && machine.entryFrame()[0] == Word(expected));
        }
    }
}

// The cell holding the pointer is directly addressable. The pointee
// still needs an ordinary VM address check. An intervening update via an
// alias must not change the original pointer's second use.
void pointerCells() {
    using enum Type;
    for (bool global : {false, true})
        for (bool overwrite : {false, true}) {
            Module m;
            m.globals = {0, 23, 47};
            auto& f = m.functions.emplace_back("pointer snapshot");
            f.locals = 1;
            const Id input = f.parameter(0, pointer), alias = f.parameter(0, pointer);
            const Id cell =
                global ? f.emit(0, {Kind::global, pointer, 1}) : f.emit(0, {Kind::local, pointer});
            auto write = [&](Id target, Id value) { f.emit(0, {Kind::store, unit, 0, {target, value}}); };
            write(cell, input);
            const Id saved = f.emit(0, {Kind::load, pointer, 0, {cell}});
            const Id old = f.emit(0, {Kind::load, u64, 0, {saved}});
            const Id delta = f.constant(0, 3, u64);
            if (overwrite) write(alias, delta);
            write(saved, f.compute(0, Op::ADD, u64, {old, delta}));
            f.ret(0);
            for (bool optimize : {false, true}) {
                const auto p = lower(m, optimize);
                if (optimize && !overwrite) {
                    CHECK(p.code.size() == 3);
                    const auto mode = global ? vm::Mode::indirectAbsolute : vm::Mode::indirect;
                    CHECK(p.code[1].op == Op::ADD && p.code[1].mode(1) == mode);
                    CHECK(p.code[1].mode(0) == mode);
                }
                const Word home = addr(global ? 1 : 6);
                for (Word target : std::array<Word, 4>{0, ~Word{}, addr(2), home}) {
                    vm::Machine machine(p);
                    machine.entryFrame()[0] = target;
                    machine.entryFrame()[1] = home;
                    const auto result = machine.execute();
                    if (target == addr(2)) {
                        CHECK(result && machine.memory()[adventure::vm::globalBase + 1] == 26);
                        CHECK(machine.memory()[home] == (overwrite ? 3 : addr(2)));
                    } else if (target == home) {
                        CHECK(result && machine.memory()[home] == home + 3);
                    } else {
                        CHECK(result.fault == vm::Fault::address && machine.memory()[home] == target);
                    }
                    CHECK(machine.memory()[adventure::vm::globalBase + 2] == 47);
                }
            }
        }
}

void callbackTable() {
    using enum Type;
    enum class Guard { upper, mask, remainder, join, signedLess, loose };
    for (auto mode :
         {Guard::upper, Guard::mask, Guard::remainder, Guard::join, Guard::signedLess, Guard::loose}) {
        Module m;
        m.globals = {2, 3};
        auto& f = m.functions.emplace_back("dispatch", u64);
        const Id x = f.parameter(0, u64);
        const Id use = f.addBlock(), skip = f.addBlock();
        const Id two = f.constant(0, 2, u64);
        Id index = x;
        if (mode == Guard::mask || mode == Guard::remainder) {
            index = mode == Guard::mask ? f.compute(0, Op::AND, u64, {x, f.constant(0, 1)})
                                        : f.compute(0, Op::UREM, u64, {x, two});
            f.jump(0, use);
        } else {
            const Id limit = mode == Guard::loose ? f.constant(0, 123) : two;
            const auto op = mode == Guard::signedLess ? Op::SLT : Op::ULT;
            f.branch(0, f.compute(0, op, Type::mask, {x, limit}), {use}, {mode == Guard::join ? use : skip});
        }
        f.ret(skip, f.constant(skip, 0, u64));
        const Id base = f.emit(use, {Kind::global, pointer, 1});
        const Id address = f.compute(use, Op::ADD, pointer, {index, base});
        const Id target = f.emit(use, {Kind::load, pointer, 0, {address}});
        const Id arg = f.constant(use, 3, u64);
        f.ret(use, f.emit(use, {Kind::callIndirect, u64, 0, {target, arg}}));
        for (auto amount : {11, 19}) {
            auto& g = m.functions.emplace_back("adjust", u64);
            const Id input = g.parameter(0, u64);
            // Replace the first callback. The next dispatch must read it.
            const Id table = g.emit(0, {Kind::global, pointer, 1});
            const Id next = g.emit(0, {Kind::function, pointer, 2});
            g.emit(0, {Kind::store, unit, 0, {table, next}});
            g.ret(0, g.compute(0, Op::ADD, u64, {input, g.constant(0, amount)}));
        }
        for (bool optimize : {false, true}) {
            auto p = lower(m, optimize);
            auto call = std::ranges::find(p.code, Op::CALLR, &vm::Instruction::op);
            CHECK(call != p.code.end());
            const bool bounded = mode == Guard::upper || mode == Guard::mask || mode == Guard::remainder;
            CHECK((call->mode(0) == vm::Mode::indirect) == (optimize && bounded));
            vm::Machine machine(p);
            CHECK(machine.execute() && machine.entryFrame()[0] == 14);
            CHECK(machine.execute() && machine.entryFrame()[0] == 22);
            machine.entryFrame()[1] = bounded || mode == Guard::loose ? ~Word{} : Word(0) - vm::globalBase;
            const auto result = machine.execute();
            if (bounded) {
                CHECK(result && machine.entryFrame()[0] == (mode == Guard::upper ? 0u : 22u));
            } else if (mode == Guard::loose) {
                CHECK(result && machine.entryFrame()[0] == 0);
            } else {
                CHECK(result.fault == vm::Fault::address);
            }
            if (mode == Guard::join || mode == Guard::loose) {
                // Point at the outgoing argument itself. This raw IR
                // target must be read before the value 3 overwrites it.
                const auto slot = call->value[1] + 1;
                vm::Machine fresh(p);
                fresh.entryFrame()[slot] = 2;
                fresh.entryFrame()[1] = p.globals.size() + slot;
                CHECK(fresh.execute() && fresh.entryFrame()[0] == 14);
            }
            p.globals[0] = 0;
            CHECK(vm::Machine(p).execute().fault == vm::Fault::functionPointer);
        }
    }
}

void maskedCallbacks() {
    using enum Type;
    enum class Mode { two, fullWord, wide, raw, offset, stride, arithmetic };
    for (Mode mode :
         {Mode::two, Mode::fullWord, Mode::wide, Mode::raw, Mode::offset, Mode::stride, Mode::arithmetic}) {
        Module m;
        m.globals = {2, 3};
        if (mode == Mode::fullWord) m.globals.resize(64, 2);
        auto& f = m.functions.emplace_back("shifting table bound", u64);
        const Id input = f.parameter(0, u64), offset = f.parameter(0, u64);
        const Id head = f.addBlock(), body = f.addBlock(), done = f.addBlock();
        const Id init = mode == Mode::offset ? offset : f.constant(0, 0, u64);
        const Id bound = f.constant(0, mode == Mode::wide ? 7 : 3, u64);
        const Id bits =
            mode == Mode::raw || mode == Mode::fullWord ? input : f.compute(0, Op::AND, u64, {input, bound});
        f.jump(0, head, {init, bits, f.constant(0, 4, u64)});
        const Id i = f.parameter(head, u64), mask = f.parameter(head, u64), total = f.parameter(head, u64);
        f.branch(head, mask, {body}, {done});
        const Id table = f.emit(body, {Kind::global, pointer, 1});
        const Id addr = f.compute(body, Op::ADD, pointer, {table, i});
        const Id target = f.emit(body, {Kind::load, pointer, 0, {addr}});
        const Id result = f.emit(body, {Kind::callIndirect, u64, 0, {target, total}});
        const Id next = f.compute(body, Op::ADD, u64, {i, f.constant(body, mode == Mode::stride ? 2 : 1)});
        const auto shift = mode == Mode::arithmetic ? Op::SAR : Op::SHR;
        const Id remaining = f.compute(body, shift, u64, {mask, f.constant(body, 1)});
        f.jump(body, head, {next, remaining, result});
        f.ret(done, total);
        for (Word add : {11, 19}) {
            auto& g = m.functions.emplace_back("replace second callback", u64);
            const Id x = g.parameter(0, u64);
            const Id cell = g.emit(0, {Kind::global, pointer, 2});
            const Id first = g.emit(0, {Kind::function, pointer, 1});
            g.emit(0, {Kind::store, unit, 0, {cell, first}});
            g.ret(0, g.compute(0, Op::ADD, u64, {x, g.constant(0, add)}));
        }
        const bool bounded = mode == Mode::two || mode == Mode::fullWord;
        for (bool optimize : {false, true}) {
            auto p = lower(m, optimize);
            const auto call = std::ranges::find(p.code, Op::CALLR, &vm::Instruction::op);
            CHECK(call != p.code.end());
            CHECK((call->mode(0) == vm::Mode::indirect) == (bounded && optimize));
            vm::Machine machine(p);
            auto frame = machine.entryFrame();
            CHECK(machine.execute() && frame[0] == 4);
            frame[1] = bounded ? ~Word{} : 1;
            if (mode == Mode::offset) {
                // A variable initial index can name the outgoing argument.
                const auto slot = call->value[1] + 1;
                frame[slot] = 2;
                frame[2] = p.globals.size() + slot;
            }
            CHECK(machine.execute() && frame[0] == 4 + 11 * (bounded ? p.globals.size() : 1));
            CHECK(machine.memory()[adventure::vm::globalBase + 1] == 2);
            p.globals[0] = 0;
            vm::Machine broken(p);
            broken.entryFrame()[1] = 1;
            CHECK(broken.execute().fault == vm::Fault::functionPointer);
        }
    }
}

void argumentArea() {
    using enum Type;
    Module m;
    auto& f = m.functions.emplace_back("outgoing area", u64);
    f.locals = 2;
    const Id offset = f.parameter(0, u64), x = f.parameter(0, u64);
    const Id target = f.emit(0, {Kind::function, pointer, 1});
    const Id first = f.emit(0, {Kind::local, pointer});
    f.emit(0, {Kind::callIndirect, unit, 0, {target, first, x}});
    // The previous address still has one ordinary use. It must survive
    // the second call overwriting the whole outgoing argument area.
    const Id second = f.emit(0, {Kind::local, pointer, 1});
    const Id doubled = f.compute(0, Op::ADD, u64, {x, x});
    f.emit(0, {Kind::call, unit, 1, {second, doubled}});
    const Id address = f.compute(0, Op::ADD, pointer, {first, offset});
    f.ret(0, f.emit(0, {Kind::load, u64, 0, {address}}));
    auto& write = m.functions.emplace_back("write");
    const Id dest = write.parameter(0, pointer), value = write.parameter(0, u64);
    write.emit(0, {Kind::store, unit, 0, {dest, value}});
    write.ret(0);
    for (bool optimize : {false, true}) {
        auto p = lower(m, optimize);
        if (optimize) {
            const auto site = std::ranges::find(p.code, Op::CALL, &vm::Instruction::op);
            CHECK(site != p.code.end() && site - p.code.begin() >= 2);
            CHECK(site[-2].op == Op::ADD && site[-2].value[0] == site->value[0] + 1);
            CHECK(site[-1].op == Op::LEA && site[-1].value[0] == site->value[0]);
        }
        vm::Machine machine(p);
        machine.entryFrame()[2] = 103;
        CHECK(machine.execute() && machine.entryFrame()[0] == 103);
        machine.entryFrame()[1] = 1;
        CHECK(machine.execute() && machine.entryFrame()[0] == 206);
    }
}

void stagedArguments() {
    using enum Type;
    for (bool alias : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("prepare arguments", u64);
        const Id x = f.parameter(0, u64), ptr = f.parameter(0, pointer);
        const Id first = f.compute(0, Op::ADD, u64, {x, x});
        const Id second = alias ? f.emit(0, {Kind::load, u64, 0, {ptr}}) : f.compute(0, Op::MUL, u64, {x, x});
        f.ret(0, f.emit(0, {Kind::call, u64, 1, {first, second}}));
        auto& sum = m.functions.emplace_back("sum", u64);
        const Id a = sum.parameter(0, u64), b = sum.parameter(0, u64);
        sum.ret(0, sum.compute(0, Op::ADD, u64, {a, b}));

        for (bool optimize : {false, true}) {
            const auto p = lower(m, optimize);
            const auto call = std::ranges::find(p.code, Op::CALL, &vm::Instruction::op);
            CHECK(call != p.code.end());
            const auto slot = call->value[0] + 1;
            if (optimize && !alias) {
                CHECK(call - p.code.begin() == 2);
                CHECK(call[-2].value[0] == slot && call[-1].value[0] == slot + 1);
            }
            // An unknown load can name the outgoing area itself. It must
            // see the original contents, before staging the first argument.
            vm::Machine machine(p);
            machine.entryFrame()[1] = 5;
            machine.entryFrame()[2] = slot + vm::globalBase;
            machine.entryFrame()[slot] = 31;
            CHECK(machine.execute() && machine.entryFrame()[0] == (alias ? 41u : 35u));
        }
    }

    // A void call's first argument would overwrite the result of the
    // previous call before the second argument has consumed it.
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("overlapping call areas");
    const Id x = f.parameter(0, u64), previous = f.emit(0, {Kind::call, u64, 1});
    const Id first = f.compute(0, Op::ADD, u64, {x, x});
    const Id second = f.compute(0, Op::MUL, u64, {previous, x});
    f.emit(0, {Kind::call, unit, 2, {first, second}});
    f.ret(0);
    auto& get = m.functions.emplace_back("get", u64);
    get.ret(0, get.constant(0, 9, u64));
    auto& save = m.functions.emplace_back("save");
    const Id a = save.parameter(0, u64), b = save.parameter(0, u64);
    const Id out = save.emit(0, {Kind::global, pointer, 1});
    save.emit(0, {Kind::store, unit, 0, {out, save.compute(0, Op::ADD, u64, {a, b})}});
    save.ret(0);
    for (bool optimize : {false, true}) {
        vm::Machine machine(lower(m, optimize));
        machine.entryFrame()[0] = 3;
        CHECK(machine.execute() && machine.memory()[adventure::vm::globalBase] == 33);
    }
}

void callResults() {
    Module m;
    m.globals = {5, 7};
    auto& f = m.functions.emplace_back("call and commit");
    Id callback = f.parameter(0, Type::pointer), x = f.parameter(0, Type::u64);
    Id a = f.emit(0, {Kind::callIndirect, Type::u64, 0, {callback, x}});
    Id first = f.emit(0, {Kind::global, Type::pointer, 1});
    f.emit(0, {Kind::store, Type::unit, 0, {first, a}});
    Id b = probes::emit(f, 0, Type::u64, 0, {x});
    Id second = f.emit(0, {Kind::global, Type::pointer, 2});
    f.emit(0, {Kind::store, Type::unit, 0, {second, b}});
    f.ret(0);
    auto& g = m.functions.emplace_back("double", Type::u64);
    Id y = g.parameter(0, Type::u64);
    g.ret(0, g.compute(0, Op::ADD, Type::u64, {y, y}));
    for (bool optimize : {false, true}) {
        unsigned calls = 0;
        auto handler = probes::handler(1, 11, [&](auto in, auto out) {
            ++calls;
            out[0] = in[0] + 3;
            return in[0] != 0;
        });
        auto program = lower(m, optimize);
        vm::Machine machine(program, {}, {handler});
        CHECK(machine.execute().fault == vm::Fault::functionPointer && !calls);
        CHECK(machine.memory()[adventure::vm::globalBase] == 5 &&
              machine.memory()[adventure::vm::globalBase + 1] == 7);
        vm::Machine rejected(program, {}, {handler});
        rejected.entryFrame()[0] = 2;
        CHECK(rejected.execute().fault == vm::Fault::system && calls == 1);
        CHECK(rejected.memory()[addr(1)] == 0 && rejected.memory()[addr(2)] == 7);
        vm::Machine valid(program, {}, {handler});
        valid.entryFrame()[0] = 2;
        valid.entryFrame()[1] = 8;
        CHECK(valid.execute() && calls == 2);
        CHECK(valid.memory()[addr(1)] == 16 && valid.memory()[addr(2)] == 11);
    }
}

// Discarding a result still requires the ABI return slot, all side
// effects in order and the same fault checks as a consumed result.
void discardedResults() {
    using enum Type;
    Module m;
    m.globals = {0};
    auto& f = m.functions.emplace_back("discard");
    const Id x = f.parameter(0, u64), cb = f.parameter(0, pointer);
    f.emit(0, {Kind::call, u64, 1, {x}});
    f.emit(0, {Kind::callIndirect, u64, 0, {cb, x}});
    probes::emit(f, 0, u64, 0, {x});
    f.ret(0);
    auto& g = m.functions.emplace_back("add", u64);
    const Id arg = g.parameter(0, u64), dest = g.emit(0, {Kind::global, pointer, 1});
    const Id old = g.emit(0, {Kind::load, u64, 0, {dest}});
    const Id total = g.compute(0, Op::ADD, u64, {old, arg});
    g.emit(0, {Kind::store, unit, 0, {dest, total}});
    g.ret(0, total);
    for (bool optimize : {false, true}) {
        const auto p = lower(m, optimize);
        if (optimize) {
            // Two parameters, probe buffer, SYS status and two outgoing cells.
            CHECK(p.functions.front().slots == 6);
            const auto code = std::span(p.code).first(p.functions.at(1).entry);
            CHECK(std::ranges::count(code, Op::MOV, &vm::Instruction::op) == 3);
        }
        Word log = 0;
        auto handler = probes::handler(1, 5, [&](auto in, auto out) {
            log = log * 10 + in[0];
            out[0] = 99;
            return in[0] != 7;
        });
        vm::Machine machine(p, {}, {handler});
        machine.entryFrame()[0] = 3;
        CHECK(machine.execute().fault == vm::Fault::functionPointer);
        CHECK(machine.memory()[adventure::vm::globalBase] == 3 && log == 0);
        vm::Machine rejected(p, {}, {handler});
        rejected.entryFrame()[1] = 2;
        rejected.entryFrame()[0] = 7;
        CHECK(rejected.execute().fault == vm::Fault::system);
        CHECK(rejected.memory()[addr(1)] == 14 && log == 7);
        vm::Machine valid(p, {}, {handler});
        valid.entryFrame()[1] = 2;
        valid.entryFrame()[0] = 5;
        CHECK(valid.execute() && valid.memory()[addr(1)] == 10 && log == 75);
    }
}

void callScratch() {
    using enum Type;
    enum class Use { twice, pointer, literal, heap, call, alias };
    for (auto use : {Use::twice, Use::pointer, Use::literal, Use::heap, Use::call, Use::alias}) {
        Module m;
        m.globals = {17, 31};
        auto& f = m.functions.emplace_back("call result", u64);
        const Id address = f.parameter(0, pointer);
        const Id value = f.emit(0, {Kind::call, u64, 1});
        Id extra = value;
        Word expected = 22;
        if (use == Use::pointer || use == Use::literal || use == Use::heap) {
            // Only the literal outside the fixed segment needs the
            // same scratch slot as the preceding call result.
            const auto ptr =
                use == Use::pointer ? address : f.constant(0, use == Use::heap ? 4096 : addr(2), pointer);
            extra = f.emit(0, {Kind::load, u64, 0, {ptr}});
            expected = use == Use::heap ? 11 : 42;
        } else if (use == Use::call) {
            extra = f.emit(0, {Kind::call, u64, 2});
            expected = 28;
        } else if (use == Use::alias) {
            extra = f.constant(0, 17, u64);
            f.emit(0, {Kind::store, unit, 0, {address, extra}});
            expected = 28;
        }
        f.ret(0, f.compute(0, Op::ADD, u64, {value, extra}));
        for (Word v : {11, 17}) {
            auto& callee = m.functions.emplace_back("constant", u64);
            callee.ret(0, callee.constant(0, v, u64));
        }
        for (bool optimize : {false, true}) {
            const auto p = lower(m, optimize);
            CHECK(p.code[0].op == Op::CALL);
            if (optimize && (use == Use::twice || use == Use::pointer || use == Use::literal))
                CHECK(p.code[1].op == Op::ADD && p.code[1].value[1] == p.code[0].value[0]);
            vm::Machine machine(p);
            const Word scratch = m.globals.size() + vm::globalBase + p.code[0].value[0];
            machine.entryFrame()[1] = use == Use::alias ? scratch : addr(2);
            CHECK(machine.execute() && machine.entryFrame()[0] == expected);
            if (use == Use::alias) CHECK(machine.memory()[scratch] == 17);
        }
    }
}

// Vary the copy graph on both incoming edges, the aliasing of a pointer
// argument with globals and local fields, and the state carried by the loop.
void randomLoops() {
    std::mt19937_64 rng(0xade1);
    for (int trial = 0; trial < 256; ++trial) {
        Module m;
        m.globals = {rng(), rng()};
        auto& f = m.functions.emplace_back("generated loop", Type::u64);
        f.locals = 2;
        Id header = f.addBlock(), body = f.addBlock(), join = f.addBlock(), done = f.addBlock();
        Id steps = f.parameter(0, Type::u64), seed = f.parameter(0, Type::u64);
        Id ptr = f.parameter(0, Type::pointer), one = f.constant(0, 1, Type::u64);
        Id a = f.emit(0, {Kind::local, Type::pointer, 0});
        Id b = f.compute(0, Op::ADD, Type::pointer, {a, one});
        Id addresses[]{a, b, ptr, f.emit(0, {Kind::global, Type::pointer, 1}),
                       f.emit(0, {Kind::global, Type::pointer, 2})};
        auto choose = [&](const auto& values) { return values[rng() % std::size(values)]; };
        auto store = [&](Id block, Id address, Id v) {
            f.emit(block, {Kind::store, Type::unit, 0, {address, v}});
        };
        auto load = [&](Id block, Id address) {
            return f.emit(block, {Kind::load, Type::u64, 0, {address}});
        };
        store(0, a, seed);
        store(0, b, steps);
        if (trial % 3) {
            // Incoming temporaries compete with a constant or a repeated
            // argument. Their slots may already be free at the loop head.
            Id left = f.compute(0, Op::ADD, Type::u64, {steps, seed});
            Id right = f.compute(0, Op::XOR, Type::u64, {steps, seed});
            f.jump(0, header, {steps, left, trial % 2 ? one : right, trial % 2 ? right : left});
        } else {
            f.jump(0, header, {steps, seed, one, steps});
        }
        Id i = f.parameter(header, Type::u64), x = f.parameter(header, Type::u64),
           y = f.parameter(header, Type::u64), z = f.parameter(header, Type::u64);
        f.branch(header, i, {body}, {done});
        Id old = load(body, choose(addresses));
        constexpr Op operations[]{Op::XOR, Op::SUB, Op::ADD, Op::SHL, Op::MUL, Op::UDIV};
        Id rhs = trial % 5 ? y : f.compute(body, Op::MOV, Type::u64, {y});
        Id result = f.compute(body, choose(operations), Type::u64, {old, rhs});
        store(body, choose(addresses), result);
        Id values[]{x, y, z, seed, one, result, old, i};
        auto side = [&] { return Edge{join, {choose(values), choose(values), choose(values)}}; };
        auto yes = side(), no = side();
        Id condition = trial % 2 ? load(body, choose(addresses)) : choose(values);
        f.branch(body, condition, std::move(yes), std::move(no));
        Id p = f.parameter(join, Type::u64), q = f.parameter(join, Type::u64),
           r = f.parameter(join, Type::u64);
        Id next = f.compute(join, Op::SUB, Type::u64, {i, one});
        f.jump(join, header, {next, q, r, p});
        f.ret(done, f.compute(done, Op::IADD3, Type::u64, {x, y, z}));

        auto raw = lower(m, false), folded = lower(m);
        // One-based offsets relative to the global region.
        constexpr Word pointers[]{0, 1, 2, 7, 8, ~Word(0)};
        for (unsigned n = 0; n < 24; ++n) {
            vm::Machine plain(raw), optimized(folded);
            std::array<Word, 3> input{rng() % 20, n % 6 ? rng() : 0, addr(pointers[n % 6])};
            for (auto* machine : {&plain, &optimized})
                std::ranges::copy(input, machine->entryFrame().begin() + 1);
            auto before = plain.execute(), after = optimized.execute();
            CHECK(before.fault == after.fault && before.fault != vm::Fault::budget);
            if (before) CHECK(plain.entryFrame()[0] == optimized.entryFrame()[0]);
            for (Index cell : {1, 2, 7, 8})
                CHECK(plain.memory()[addr(cell)] == optimized.memory()[addr(cell)]);
        }
    }
}
} // namespace

int main() {
    largeRecursive(false);
    largeRecursive(true);
    wideLoop();
    scan();
    sharedReturn();
    accumulatorEdges();
    forwardLatch();
    skippedUpdate();
    joinedCalls();
    loopEntrySlots();
    rawMove();
    rotatedLoop();
    indirectLoopTest();
    splitLoopExit();
    nestedLoops();
    sharedLoopReturn();
    branchBits();
    compareJumps();
    initialTest();
    frameOffsets();
    relocatedOffsets();
    fusedAccesses();
    operandReads();
    referenceInputs();
    indirectCopies();
    repeatedStores();
    indexedTransfers();
    indexedStores();
    fixedInputs();
    pointerCells();
    callbackTable();
    maskedCallbacks();
    argumentArea();
    stagedArguments();
    callResults();
    discardedResults();
    callScratch();
    randomLoops();
    for (auto mode : {Lowering::reference, Lowering::compact, Lowering::optimized}) {
        carried(mode);
        permutations(mode);
        edgeChoice(mode);
        recursive(mode);
        memory(mode);
        extensions(mode);
        faults(mode);
    }
}
