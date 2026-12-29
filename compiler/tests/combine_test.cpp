#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "opcodes.hpp"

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

Word execute(vm::Machine& vm, std::initializer_list<Word> args) {
    CHECK(vm.entryFrame().size() >= args.size() + 1);
    std::copy(args.begin(), args.end(), vm.entryFrame().begin() + 1);
    CHECK(vm.execute());
    return vm.entryFrame()[0];
}

// The straight-line examples must actually save VM instructions, not merely
// reduce the SSA count at the expense of extra moves.
vm::Program fused(Module& m, const vm::Program& original, Op expected, unsigned saving) {
    auto count = size(m.functions[0]);
    std::vector<PassReport> reports;
    combine(m, reports);
    verify(m);
    CHECK(reports.size() == 1 && reports[0].pass == "combine");
    CHECK(reports[0].before == count && reports[0].after + saving == count);
    auto p = lower(m);
    CHECK(p.code.size() + saving == original.code.size());
    CHECK(std::ranges::count(p.code, expected, &vm::Instruction::op) == 1);
    return p;
}

constexpr Word samples[]{0,
                         1,
                         ~Word(0),
                         0x8000000000000000ull,
                         0x8000000000000001ull,
                         0x3ff0000000000000ull,
                         0x7fefffffffffffffull,
                         0x7ff0000000000000ull,
                         0xfff0000000000000ull,
                         0x7ff0000000000001ull,
                         0xfff8000000001234ull};

// A comparison has identical bits at every position. A raw mask-typed
// parameter does not. Also keep the original shift count live as data.
void weightedConditions() {
    using enum Type;
    for (bool raw : {false, true}) {
        for (Word count : {Word(0), Word(5), Word(63), Word(68), ~Word{}}) {
            Module m;
            auto& f = m.functions.emplace_back("flag", u64);
            Id a = f.parameter(0, mask), b = f.parameter(0, u64);
            Id flag = raw ? a : f.compute(0, Op::ULT, mask, {a, b});
            Id bit = f.compute(0, Op::NEG, i64, {flag});
            Id n = f.constant(0, count, u64);
            Id weight = f.compute(0, Op::SHL, i64, {bit, n});
            Id cast = f.compute(0, Op::MOV, u64, {weight});
            f.ret(0, f.compute(0, Op::XOR, u64, {n, cast}));
            vm::Machine before(lower(m));
            std::vector<PassReport> reports;
            combine(m, reports);
            verify(m);
            auto code = lower(m);
            if (!raw) CHECK(code.code.size() == 3 && code.code[1].op == Op::LOP3);
            vm::Machine after(code);
            for (Word x : samples)
                for (Word y : samples)
                    CHECK(execute(before, {x, y}) == execute(after, {x, y}));
        }

        for (Word field : {Word(2), Word(0x7c0), Word(0xf) << 60}) {
            Module m;
            auto& f = m.functions.emplace_back("fill", u64);
            Id x = f.parameter(0, u64), y = f.parameter(0, mask);
            Id flag = raw ? y : f.compute(0, Op::ULT, mask, {x, y});
            Id keep = f.compute(0, Op::AND, u64, {x, f.constant(0, ~field, u64)});
            Id bits = f.compute(0, Op::AND, u64, {flag, f.constant(0, field, u64)});
            f.ret(0, f.compute(0, Op::OR, u64, {keep, bits}));
            vm::Machine before(lower(m));
            std::vector<PassReport> reports;
            combine(m, reports);
            verify(m);
            auto code = lower(m);
            const auto insert = std::ranges::find(code.code, Op::BFI, &vm::Instruction::op);
            // At the high end a raw mask still permits the reverse
            // operation, inserting the original low bits at position 0.
            if (raw) {
                CHECK(insert == code.code.end() || insert->extra == vm::bitField(0, 60));
            } else {
                CHECK(insert != code.code.end());
                CHECK(insert->extra == vm::bitField(std::countr_zero(field), std::popcount(field)));
            }
            vm::Machine after(code);
            for (Word a : samples)
                for (Word b : samples)
                    CHECK(execute(before, {a, b}) == execute(after, {a, b}));
        }
    }
}

void lowBitInserts() {
    using enum Type;
    for (Index width : {1u, 2u}) {
        for (bool shared : {false, true}) {
            for (bool explicitField : {false, true}) {
                Module m;
                auto& f = m.functions.emplace_back("insert", u64);
                Id x = f.parameter(0, u64), y = f.parameter(0, u64);
                Id negative = f.compute(0, Op::NEG, i64, {y});
                Id bits = f.compute(0, Op::MOV, u64, {negative});
                const Index pos = 64 - width;
                Id out;
                if (explicitField) {
                    out = f.compute(0, Op::BFI, u64, {x, bits}, vm::bitField(pos, width));
                } else {
                    Id clear = f.constant(0, ~Word{} >> width, u64);
                    Id low = f.compute(0, Op::AND, u64, {x, clear});
                    Id high = f.compute(0, Op::SHL, u64, {bits, f.constant(0, pos, u64)});
                    out = f.compute(0, Op::OR, u64, {low, high});
                }
                if (shared) out = f.compute(0, Op::ADD, u64, {out, bits});
                f.ret(0, out);
                vm::Machine before(lower(m));
                std::vector<PassReport> reports;
                combine(m, reports);
                verify(m);
                auto p = lower(m);
                if (width == 1 && !shared)
                    CHECK(p.code.size() == 2 && p.code[0].op == Op::BFI);
                vm::Machine after(p);
                for (Word a : samples)
                    for (Word b : samples)
                        CHECK(execute(before, {a, b}) == execute(after, {a, b}));
            }
        }
    }
}

void packedOperations() {
    std::mt19937_64 random(0xadccbee5);
    // Always compare with the unfused instruction stream. Include negative
    // patterns that look similar but must preserve a gap or a shared value.
    auto check = [&](Op expected, unsigned saving, auto expression) {
        Module m;
        auto& f = m.functions.emplace_back("packed", Type::u64);
        Id x = f.parameter(0, Type::u64), y = f.parameter(0, Type::u64);
        auto c = [&](Word bits) { return f.constant(0, bits, Type::u64); };
        auto op = [&](Op code, Id a, Id b = none) {
            return f.compute(0, code, Type::u64, b == none ? std::vector{a} : std::vector{a, b});
        };
        f.ret(0, expression(x, y, c, op));
        const auto original = lower(m);
        vm::Machine before(original);
        std::vector<PassReport> reports;
        auto optimized = [&] {
            if (expected != Op::NOP) return fused(m, original, expected, saving);
            combine(m, reports);
            verify(m);
            return lower(m);
        }();
        vm::Machine after(std::move(optimized));
        auto compare = [&](Word a, Word b) { CHECK(execute(before, {a, b}) == execute(after, {a, b})); };
        for (Word a : samples)
            for (Word b : {Word(0), Word(1), Word(63), Word(64), Word(65), ~Word(0)}) compare(a, b);
        for (int i = 0; i < 64; ++i) compare(random(), random());
    };
    for (bool reverse : {false, true}) {
        for (auto [op, result] : {std::pair{Op::AND, Op::BCLR}, {Op::OR, Op::BSET}, {Op::XOR, Op::BTOG}}) {
            check(result, op == Op::AND ? 2 : 1, [=](Id x, Id n, auto c, auto emit) {
                Id bit = emit(Op::SHL, c(1), n);
                if (op == Op::AND) bit = emit(Op::NOT, bit);
                return reverse ? emit(op, bit, x) : emit(op, x, bit);
            });
        }
        for (Op op : {Op::SHR, Op::SAR, Op::SHL}) {
            check(Op::BTEST, 2, [=](Id x, Id n, auto c, auto emit) {
                Id bit = op == Op::SHL ? emit(Op::AND, x, emit(op, c(1), n))
                                       : emit(Op::AND, c(1), emit(op, x, n));
                return reverse ? emit(Op::NE, c(0), bit) : emit(Op::NE, bit, c(0));
            });
        }
        for (Op op : {Op::ADD, Op::SUB, Op::NEG}) {
            check(op == Op::NEG ? Op::BLSI : Op::BLSR, 1, [=](Id x, Id, auto c, auto emit) {
                Id other = op == Op::NEG ? emit(op, x) : emit(op, x, c(op == Op::ADD ? ~Word(0) : 1));
                return reverse ? emit(Op::AND, other, x) : emit(Op::AND, x, other);
            });
        }
    }
    for (auto [pos, width] : {std::pair{0, 1}, {0, 63}, {1, 63}, {63, 1}, {21, 21}, {42, 21}}) {
        const Word low = ~Word(0) >> (64 - width);
        for (Op op : {Op::SHR, Op::SAR}) {
            check(Op::BFE, 1, [=](Id x, Id, auto c, auto emit) {
                return emit(Op::AND, c(low), emit(op, x, c(pos + 64)));
            });
        }
        check(Op::SBFE, 1, [=](Id x, Id, auto c, auto emit) {
            return emit(Op::SAR, emit(Op::SHL, x, c(64 - pos - width)), c(64 - width));
        });
        for (bool first : {false, true}) {
            check(Op::BFI, pos ? 3 : 2, [=](Id x, Id y, auto c, auto emit) {
                Id keep = emit(Op::AND, x, c(~(low << pos)));
                Id put = y;
                if (first && pos) put = emit(Op::SHL, put, c(pos));
                put = emit(Op::AND, c(first ? low << pos : low), put);
                if (!first && pos) put = emit(Op::SHL, put, c(pos));
                return first ? emit(Op::XOR, keep, put) : emit(Op::OR, put, keep);
            });
        }
    }
    for (bool first : {false, true}) {
        for (auto op : {Op::OR, Op::XOR}) {
            check(Op::GREV, 27, [=](Id x, Id, auto c, auto emit) {
                for (unsigned k : {1, 2, 4, 8, 16}) {
                    Word low = ~Word{} / ((Word{1} << k) + 1);
                    Id left = first ? emit(Op::SHL, emit(Op::AND, x, c(low)), c(k))
                                    : emit(Op::AND, c(~low), emit(Op::SHL, x, c(k)));
                    Id right = first ? emit(Op::SHR, emit(Op::AND, c(~low), x), c(k))
                                     : emit(Op::AND, emit(Op::SHR, x, c(k)), c(low));
                    x = emit(op, right, left);
                }
                return emit(op, emit(Op::SHL, x, c(32)), emit(Op::SHR, x, c(32)));
            });
        }
    }
    // The last exchange may consume the previous result only when no
    // other operand needs it. Different sources, signs, shifts and masks
    // must not become a permutation, even when most bits match.
    for (int variant = 0; variant < 5; ++variant) {
        check(Op::NOP, 0, [=](Id x, Id y, auto c, auto emit) {
            Id low = c(0x5555555555555555ULL);
            Id left = emit(Op::SHL, emit(Op::AND, x, low), c(1));
            Id right = emit(variant == 1 ? Op::SAR : Op::SHR, variant == 2 ? y : x,
                            c(variant == 3 ? 2 : 1));
            Id swapped = emit(Op::OR, left, emit(Op::AND, right, variant == 4 ? c(0x55555555) : low));
            Id final = emit(Op::OR, emit(Op::SHL, swapped, c(32)), emit(Op::SHR, swapped, c(32)));
            return emit(Op::ADD, final, swapped);
        });
    }
    check(Op::ROTL, 2, [](Id x, Id, auto c, auto emit) {
        return emit(Op::OR, emit(Op::SHR, x, c(52)), emit(Op::SHL, x, c(12)));
    });
    check(Op::ROTL, 3, [](Id x, Id y, auto, auto emit) {
        return emit(Op::OR, emit(Op::SHL, x, y), emit(Op::SHR, x, emit(Op::NEG, y)));
    });
    check(Op::ROTR, 3, [](Id x, Id y, auto c, auto emit) {
        return emit(Op::OR, emit(Op::SHR, x, y), emit(Op::SHL, x, emit(Op::SUB, c(64), y)));
    });
    check(Op::NOP, 0, [](Id x, Id y, auto, auto emit) {
        return emit(Op::XOR, emit(Op::SHL, x, y), emit(Op::SHR, x, emit(Op::NEG, y)));
    });
    check(Op::NOP, 0, [](Id x, Id y, auto c, auto emit) {
        return emit(Op::OR, emit(Op::SHR, x, y), emit(Op::SHL, x, emit(Op::SUB, c(63), y)));
    });
    check(Op::NOP, 0, [](Id x, Id y, auto c, auto emit) {
        Id mask = c(0xf3);
        return emit(Op::OR, emit(Op::AND, x, c(~Word(0xff))), emit(Op::AND, mask, y));
    });
    check(Op::NOP, 0, [](Id x, Id, auto c, auto emit) {
        return emit(Op::AND, emit(Op::SAR, x, c(63)), c(3));
    });
    check(Op::NOP, 0, [](Id x, Id y, auto c, auto emit) {
        Id bit = emit(Op::SHL, c(1), y);
        return emit(Op::ADD, emit(Op::OR, x, bit), bit);
    });
}

void arithmetic() {
    for (Op inner : {Op::MUL, Op::ADD, Op::FMUL}) {
        for (bool reverse : {false, true}) {
            const bool fp = inner == Op::FMUL;
            auto type = fp ? Type::f64 : Type::u64;
            Module m;
            auto& f = m.functions.emplace_back("arithmetic", type);
            auto x = f.parameter(0, type), y = f.parameter(0, type), z = f.parameter(0, type);
            Id t = f.compute(0, inner, type, {x, y});
            f.ret(0, f.compute(0, fp ? Op::FADD : Op::ADD, type, {reverse ? z : t, reverse ? t : z}));
            auto original = lower(m);
            vm::Machine before(original), after(fused(m, original,
                                                      fp                 ? Op::FMAD
                                                      : inner == Op::MUL ? Op::IMAD
                                                                         : Op::IADD3,
                                                      1));
            auto check = [&](Word x, Word y, Word z) {
                Word result = execute(before, {x, y, z});
                CHECK(execute(after, {x, y, z}) == result);
                if (!fp) CHECK(result == (inner == Op::MUL ? x * y : x + y) + z);
            };
            for (Word a : samples)
                for (Word b : samples)
                    for (Word c : samples)
                        check(a, b, c);
            std::mt19937_64 rng(9371);
            for (int i = 0; i < 4096; ++i) {
                auto a = rng(), b = rng(), c = rng();
                check(a, b, c);
            }
            if (fp) {
                // A hardware FMA would produce -2^-54 instead of +0.
                const auto a = std::bit_cast<Word>(1.0 + 0x1p-27), b = std::bit_cast<Word>(1.0 - 0x1p-27);
                CHECK(execute(after, {a, b, std::bit_cast<Word>(-1.)}) == 0);
            }
        }
    }
}

void displacements() {
    using enum Type;
    for (auto inner : {Op::ADD, Op::SUB}) {
        for (auto outer : {Op::ADD, Op::SUB}) {
            for (auto a : {Word(64), Word(0) - 7, Word(1) << 63}) {
                for (auto b : {Word(3), a, Word(0) - a}) {
                    Module m;
                    auto& f = m.functions.emplace_back("offset arithmetic", u64);
                    const Id x = f.parameter(0, u64), y = f.parameter(0, u64);
                    const Id product = f.compute(0, Op::MUL, u64, {x, y});
                    auto adjust = [&](Op op, Id v, Word value) {
                        const Id k = f.constant(0, value, u64);
                        return op == Op::ADD ? f.compute(0, op, u64, {k, v}) : f.compute(0, op, u64, {v, k});
                    };
                    f.ret(0, adjust(outer, adjust(inner, product, a), b));
                    vm::Machine original(lower(m, false));
                    std::vector<PassReport> reports;
                    combine(m, reports);
                    const auto program = lower(m);
                    CHECK(program.code.size() == 2);
                    CHECK(program.code.front().op == Op::MUL || program.code.front().op == Op::IMAD);
                    vm::Machine optimized(program);
                    for (Word v : samples) {
                        const auto expected = execute(original, {v, ~v});
                        CHECK(execute(optimized, {v, ~v}) == expected);
                    }
                }
            }
        }
    }

    // A two-dimensional array subscript stays a direct frame access
    // even if the row offset is shared by another computation.
    Module m;
    auto& f = m.functions.emplace_back("fixed matrix", u64);
    f.locals = 96;
    const Id data = f.emit(0, {Kind::local, pointer, 0});
    const Id row = f.constant(0, 64, u64), column = f.constant(0, 31, u64);
    const Id shifted = f.compute(0, Op::SUB, pointer, {data, f.constant(0, 5, u64)});
    const Id first = f.compute(0, Op::ADD, pointer, {shifted, f.constant(0, 5, u64)});
    const Id start = f.compute(0, Op::ADD, pointer, {first, row});
    const Id address = f.compute(0, Op::ADD, pointer, {start, column});
    f.emit(0, {Kind::store, unit, 0, {address, row}});
    f.ret(0, f.emit(0, {Kind::load, u64, 0, {address}}));
    std::vector<PassReport> reports;
    combine(m, reports);
    const auto p = lower(m);
    CHECK(p.code.size() == 3 && p.code[0].mode(0) == vm::Mode::local && p.code[0].value[0] == 96);
    vm::Machine machine(p);
    CHECK(execute(machine, {}) == 64);

    // Preserving the grouped reads avoids two copies before the store.
    Module loads;
    loads.globals = {12, 3};
    auto& g = loads.functions.emplace_back("grouped reads", u64);
    const Id a = g.parameter(0, pointer), b = g.parameter(0, pointer);
    const Id left = g.emit(0, {Kind::load, u64, 0, {a}});
    const Id right = g.emit(0, {Kind::load, u64, 0, {b}});
    const Id sum = g.compute(0, Op::ADD, u64, {left, right});
    const Id biased = g.compute(0, Op::ADD, u64, {sum, g.constant(0, 4, u64)});
    g.emit(0, {Kind::store, unit, 0, {a, g.constant(0, 42, u64)}});
    g.ret(0, g.compute(0, Op::ADD, u64, {biased, g.constant(0, 5, u64)}));
    combine(loads, reports);
    const auto q = lower(loads);
    CHECK(q.code.size() == 4 && q.code[0].op == Op::ADD);
    vm::Machine grouped(q);
    CHECK(execute(grouped, {vm::globalBase, vm::globalBase + 1}) == 24);
}

void indexedAddresses() {
    using enum Type;
    for (bool frame : {false, true}) {
        for (bool subtract : {false, true}) {
            for (bool shared : {false, true}) {
                Module m;
                auto& f = m.functions.emplace_back("indexed load", u64);
                if (frame)
                    f.locals = 16;
                else
                    m.globals.resize(16);
                const Id row = f.parameter(0, u64);
                auto cell = [&](Word i) {
                    return frame ? f.emit(0, {Kind::local, pointer, i})
                                 : f.emit(0, {Kind::global, pointer, i + 1});
                };
                const Id object = cell(0);
                const Id fixed = cell(subtract ? 7 : 9);
                const Id scale = f.compute(0, Op::MUL, u64, {row, f.constant(0, 4, u64)});
                const Id start = frame ? f.compute(0, Op::ADD, pointer, {object, scale})
                                       : f.compute(0, Op::ADD, pointer, {scale, object});
                const Id column = f.constant(0, 1, u64);
                const Id address = subtract ? f.compute(0, Op::SUB, pointer, {start, column})
                                            : f.compute(0, Op::ADD, pointer, {column, start});
                f.emit(0, {Kind::store, unit, 0, {address, column}});
                const Id value = f.emit(0, {Kind::load, u64, 0, {fixed}});
                f.ret(0, shared ? f.compute(0, Op::ADD, u64, {value, scale}) : value);
                std::vector<PassReport> reports;
                combine(m, reports);
                verify(m);
                auto p = lower(m);
                CHECK(std::ranges::count(p.code, Op::IMAD, &vm::Instruction::op) == !shared);
                vm::Machine machine(p);
                CHECK(execute(machine, {2}) == (shared ? 9 : 1));
            }
        }
    }
}

void offsetAndShift() {
    std::mt19937_64 rng(5915);
    for (Type type : {Type::i64, Type::u64}) {
        for (Op offset : {Op::ADD, Op::SUB}) {
            Module m;
            auto& f = m.functions.emplace_back("scale", type);
            auto x = f.parameter(0, type);
            constexpr Word bias = 0x8000000000000001ull, k = 0xfffffffffffffffbull;
            auto b = f.constant(0, bias, type), factor = f.constant(0, k, type);
            auto sum =
                f.compute(0, offset, type, offset == Op::ADD ? std::vector<Id>{b, x} : std::vector<Id>{x, b});
            f.ret(0, f.compute(0, Op::MUL, type, {factor, sum}));
            auto original = lower(m);
            std::vector<PassReport> reports;
            combine(m, reports);
            verify(m);
            auto code = lower(m);
            CHECK(code.code.size() + 1 == original.code.size() && code.code.front().op == Op::IMAD);
            vm::Machine a(original), bvm(code);
            for (unsigned i = 0; i < 1024; ++i) {
                Word v = rng(), expected = (offset == Op::ADD ? v + bias : v - bias) * k;
                CHECK(execute(a, {v}) == expected && execute(bvm, {v}) == expected);
            }
        }
    }
    for (Op op : {Op::SHL, Op::SHR, Op::SAR}) {
        for (Word mask : {31ull, 63ull, 0x80000000000000ffull}) {
            Module m;
            auto& f = m.functions.emplace_back("shift", Type::u64);
            auto x = f.parameter(0, Type::u64), divisor = f.parameter(0, Type::u64);
            auto n = f.compute(0, Op::UDIV, Type::u64, {x, divisor});
            auto amount = f.compute(0, Op::AND, Type::u64, {f.constant(0, mask), n});
            f.ret(0, f.compute(0, op, Type::u64, {x, amount}));
            auto original = lower(m);
            std::vector<PassReport> reports;
            combine(m, reports);
            verify(m);
            auto code = lower(m);
            CHECK(code.code.size() + (mask != 31) == original.code.size());
            vm::Machine a(original), b(code);
            for (unsigned i = 0; i < 256; ++i) {
                Word v = rng();
                CHECK(execute(a, {v, 1}) == execute(b, {v, 1}));
            }
            b.entryFrame()[2] = 0;
            CHECK(b.execute().fault == vm::Fault::divideByZero);
        }
    }
}

void pairedSums() {
    for (bool fp : {false, true}) {
        Module m;
        auto type = fp ? Type::f64 : Type::u64;
        auto& f = m.functions.emplace_back("pair", type);
        auto x = f.parameter(0, type), y = f.parameter(0, type), z = f.parameter(0, type);
        auto product = f.compute(0, fp ? Op::FMUL : Op::MUL, type, {x, y});
        auto a = f.compute(0, fp ? Op::FADD : Op::ADD, type, {z, product});
        auto b = f.compute(0, fp ? Op::FADD : Op::ADD, type, {product, y});
        f.ret(0, f.compute(0, fp ? Op::FSUB : Op::SUB, type, {a, b}));
        auto original = lower(m);
        std::vector<PassReport> reports;
        combine(m, reports);
        verify(m);
        auto p = lower(m);
        CHECK(p.code.size() + 1 == original.code.size());
        CHECK(std::ranges::count(p.code, fp ? Op::FMAD : Op::IMAD, &vm::Instruction::op) == 2);
        vm::Machine before(original), after(p);
        for (Word u : samples)
            for (Word v : samples)
                for (Word w : samples)
                    CHECK(execute(before, {u, v, w}) == execute(after, {u, v, w}));
        std::mt19937_64 rng(9072);
        for (unsigned i = 0; i < 4096; ++i) {
            Word u = rng(), v = rng(), w = rng();
            CHECK(execute(before, {u, v, w}) == execute(after, {u, v, w}));
        }
    }
}

void bitSelection() {
    for (bool predicate : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("mux", Type::u64);
        auto x = f.parameter(0, Type::u64), y = f.parameter(0, Type::u64), z = f.parameter(0, Type::u64);
        auto mask = predicate ? f.compute(0, Op::ULT, Type::mask, {x, y}) : x;
        Id yes = f.compute(0, Op::AND, Type::u64, {y, mask});
        Id no = f.compute(0, Op::AND, Type::u64, {f.compute(0, Op::NOT, Type::u64, {mask}), z});
        f.ret(0, f.compute(0, Op::OR, Type::u64, {no, yes}));
        auto original = lower(m);
        vm::Machine before(original), after(fused(m, original, predicate ? Op::SEL : Op::LOP3, 3));
        auto check = [&](Word a, Word b, Word c) {
            Word expected = predicate ? (a < b ? b : c) : ((a & b) | (~a & c));
            CHECK(execute(before, {a, b, c}) == expected);
            CHECK(execute(after, {a, b, c}) == expected);
        };
        check(1, 9, 42); // scalar selection is wrong for a partial bit mask
        check(0xf0, 0xcc, 0xaa);
        std::mt19937_64 rng(7731);
        for (int i = 0; i < 256; ++i) {
            auto a = rng(), b = rng(), c = rng();
            check(a, b, c);
        }
    }
}

void logicTrees() {
    // The three columns cover all eight possible input triples per byte.
    constexpr Word a = 0xf0f0f0f0f0f0f0f0ull, b = 0xccccccccccccccccull, c = 0xaaaaaaaaaaaaaaaaull;
    std::mt19937 rng(397);
    for (int test = 0; test < 128; test++) {
        Module m;
        auto& f = m.functions.emplace_back("bits", Type::u64);
        std::array<Id, 3> inputs;
        for (auto& id : inputs)
            id = f.parameter(0, Type::u64);
        auto value = inputs[0];
        for (int i = 0; i < 2 + test % 5; ++i) {
            constexpr Op gates[] = {Op::AND, Op::OR, Op::XOR, Op::NOT};
            auto op = gates[rng() % 4];
            if (op == Op::NOT)
                value = f.compute(0, op, Type::u64, {value});
            else
                value = f.compute(0, op, Type::u64, {inputs[rng() % 3], value});
        }
        f.ret(0, value);
        auto original = lower(m);
        vm::Machine before(original), after(fused(m, original, Op::LOP3, 1 + test % 5));
        CHECK(execute(before, {a, b, c}) == execute(after, {a, b, c}));
    }
}

void costDecisions() {
    // Early CSE of the reversed product breaks two independent FMADs.
    Module m;
    auto& f = m.functions.emplace_back("separate products", Type::f64);
    auto x = f.parameter(0, Type::f64), y = f.parameter(0, Type::f64);
    auto ratio = [&](Id a, Id b) {
        auto p = f.compute(0, Op::FMUL, Type::f64, {a, b});
        auto sum = f.compute(0, Op::FADD, Type::f64, {p, a});
        return f.compute(0, Op::FDIV, Type::f64, {sum, b});
    };
    auto left = ratio(x, y), right = ratio(y, x);
    f.ret(0, f.compute(0, Op::FADD, Type::f64, {left, right}));
    vm::Machine before(lower(m, false));
    optimize(m, 2);
    auto code = lower(m);
    CHECK(std::ranges::count(code.code, Op::FMAD, &vm::Instruction::op) == 2);
    vm::Machine after(code);
    for (Word a : samples)
        for (Word b : samples)
            CHECK(execute(before, {a, b}) == execute(after, {a, b}));

    // Duplicating this product would lose the folded read of the global.
    Module memory;
    memory.globals = {41};
    auto& g = memory.functions.emplace_back("memory operand", Type::u64);
    auto value = g.parameter(0, Type::u64);
    auto address = g.emit(0, {Kind::global, Type::pointer, 1});
    auto load = g.emit(0, {Kind::load, Type::u64, 0, {address}});
    auto product = g.compute(0, Op::MUL, Type::u64, {load, value});
    auto a = g.compute(0, Op::ADD, Type::u64, {product, value});
    auto b = g.compute(0, Op::ADD, Type::u64, {product, g.constant(0, 5)});
    g.ret(0, g.compute(0, Op::XOR, Type::u64, {a, b}));
    std::vector<PassReport> reports;
    combine(memory, reports);
    verify(memory);
    CHECK(reports.empty());
}

void protectedValues() {
    Module m;
    auto& f = m.functions.emplace_back("shared", Type::u64);
    auto x = f.parameter(0, Type::u64), y = f.parameter(0, Type::u64);
    auto product = f.compute(0, Op::MUL, Type::u64, {x, y});
    auto sum = f.compute(0, Op::ADD, Type::u64, {product, x});
    Id next = f.addBlock();
    f.jump(0, next, {product});
    Id p = f.parameter(next, Type::u64);
    f.ret(next, f.compute(next, Op::ADD, Type::u64, {sum, p}));
    std::vector<PassReport> reports;
    auto original = lower(m);
    combine(m, reports);
    // The edge also needs product. The outer ADD must not absorb sum
    // from a different block (for instance a loop preheader).
    CHECK(reports.empty());
    CHECK(lower(m).code.size() == original.code.size());

    Module traps;
    auto& g = traps.functions.emplace_back("trap", Type::u64);
    auto dividend = g.parameter(0, Type::u64), divisor = g.parameter(0, Type::u64);
    Id q = g.compute(0, Op::UDIV, Type::u64, {dividend, divisor});
    Id low = g.compute(0, Op::AND, Type::u64, {q, dividend});
    Id high = g.compute(0, Op::AND, Type::u64, {g.compute(0, Op::NOT, Type::u64, {q}), dividend});
    g.ret(0, g.compute(0, Op::OR, Type::u64, {low, high}));
    auto p0 = lower(traps);
    vm::Machine machine(fused(traps, p0, Op::LOP3, 3));
    CHECK(execute(machine, {16, 7}) == 16);
    machine.entryFrame()[2] = 0;
    CHECK(machine.execute().fault == vm::Fault::divideByZero);
}
} // namespace

int main() {
    weightedConditions();
    lowBitInserts();
    packedOperations();
    arithmetic();
    displacements();
    indexedAddresses();
    offsetAndShift();
    pairedSums();
    costDecisions();
    bitSelection();
    logicTrees();
    protectedValues();
    std::cout << "VM instruction combination checks passed\n";
}
