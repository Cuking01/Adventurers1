#include "opcodes.hpp"
#ifdef ADV_VM_TRACE
#include "trace.hpp"
#endif
#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace adventure::vm;
using enum Op;
using I = Instruction;
#define CHECK(expr)                                                                                        \
    do {                                                                                                   \
        if (!(expr))                                                                                       \
            throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr);        \
    } while (false)

namespace {
Program make(std::vector<I> code, Index slots = 4) {
    return {std::move(code), {{0, slots}}, {}, 0, allExtensions};
}
constexpr auto a = local(0), b = local(1), c = local(2), d = local(3);
constexpr Word high = Word(1) << 63, ones = ~Word(0);

// The interpreter dispatches with a static opcode. The constant folder uses
// the dynamic path. Cover both with identical inputs, including destination
// aliasing, conversion faults, signed zeros, NaNs and the largest shift counts.
void dispatchEquivalence() {
    constexpr Op operations[]{
#define ADV_VM_DATA(op, count, feature) op,
#include "computations.inc"
#undef ADV_VM_DATA
    };
    constexpr Word words[]{0, 1, 63, 64, high, ones, high + 1, 0x3ff0000000000000ULL,
                           0x7ff0000000000000ULL, 0x7ff0000000000001ULL, 0x123456789abcdef0ULL};
    for (Op op : operations) {
        const auto count = signature(op).count;
        const auto control = usesBitField(op) ? bitField(17, 41) : op == LOP3 ? 0x96u :
                             op == GREV ? 63u : op == FRINT ? 4u : 0u;
        const I instruction{op, a, a, count >= 3 ? b : Operand{}, count == 4 ? c : Operand{}, control};
        for (Word x : words) {
            for (Word y : words) {
                const Word z = x ^ (y + 7);
                const auto expected = evaluate(op, x, y, z, control);
                Machine vm(make({instruction, RET}));
                vm.entryFrame()[0] = x;
                vm.entryFrame()[1] = y;
                vm.entryFrame()[2] = z;
                const auto result = vm.execute();
                if (expected) {
                    CHECK(result && vm.entryFrame()[0] == *expected);
                    CHECK(result.remaining == Options{}.budget - 2);
                } else {
                    CHECK(result.fault == (op == F2U || op == F2I ? Fault::conversion : Fault::divideByZero));
                    CHECK(result.pc == 0 && vm.entryFrame()[0] == x);
                }
            }
        }
    }
}

void comparisonBranches() {
    constexpr Op tests[]{EQ, NE, SLT, ULT, SLE, ULE, FEQ, FEQ, FLT, FLT, FLE, FLE};
    constexpr Op jumps[]{JEQ, JNE, JSLT, JULT, JSLE, JULE, JFEQ, JFNE, JFLT, JFNLT, JFLE, JFNLE};
    constexpr Word values[]{0, 1, high - 1, high, high + 1, ones, 0x3ff0000000000000ULL,
                            0x7ff0000000000000ULL, 0xfff0000000000000ULL, 0x7ff0000000000001ULL};
    for (unsigned i = 0; i < std::size(jumps); ++i) {
        const auto op = jumps[i];
        Machine vm(make({I::branch(op, a, b, 3), {MOV, c, imm(0)}, RET, {MOV, c, imm(1)}, RET}));
        for (Word x : values) {
            for (Word y : values) {
                auto frame = vm.entryFrame();
                frame[0] = x;
                frame[1] = y;
                const auto result = vm.execute();
                CHECK(result && result.remaining == Options{}.budget - 3);
                CHECK(frame[0] == x && frame[1] == y);
                const bool negate = op == JFNE || op == JFNLT || op == JFNLE;
                CHECK(frame[2] == (bool(*evaluate(tests[i], x, y)) != negate));
            }
        }
        for (bool left : {false, true}) {
            Machine bad(make({I::branch(op, left ? indirect(0) : imm(1),
                                        left ? imm(1) : indirect(0), 1), RET}));
            const auto failure = bad.execute();
            CHECK(failure.fault == Fault::address && failure.pc == 0);
        }
    }
    Machine loop(make({I::branch(JEQ, imm(1), imm(1), 0), RET}), {.budget = 11});
    CHECK(loop.execute().fault == Fault::budget);
}

void integralRounds() {
    using enum Rounding;
    auto reference = [](Word bits, Rounding mode) -> Word {
        // Keep non-finite inputs out of native math, including signaling NaNs.
        if (((bits >> 52) & 2047) == 2047) return bits;
        const double x = std::bit_cast<double>(bits);
        if (mode == towardZero) return std::bit_cast<Word>(std::trunc(x));
        if (mode == down) return std::bit_cast<Word>(std::floor(x));
        if (mode == up) return std::bit_cast<Word>(std::ceil(x));
        // Some native round() implementations turn the immediate predecessor
        // of 0.5 into 1. Compare the exact fractional part before adding.
        const double whole = std::trunc(x);
        const double fraction = std::abs(x - whole);
        const bool grow = fraction > 0.5 || (fraction == 0.5 && (mode == nearestAway || x > 0));
        return std::bit_cast<Word>(grow ? whole + std::copysign(1.0, x) : whole);
    };
    for (Rounding mode : {towardZero, down, up, nearestAway, nearestUp}) {
        const Index control = Index(mode);
        Machine machine(make({{FRINT, a, a, {}, {}, control}, RET}));
        if (mode == nearestAway || mode == nearestUp) {
            constexpr Word belowHalf = fp(0x1.fffffffffffffp-2).value;
            CHECK(reference(belowHalf, mode) == 0);
            CHECK(reference(belowHalf | high, mode) == high);
        }
        auto check = [&](Word bits) {
            for (Word input : {bits, bits | high}) {
                const auto expected = reference(input, mode);
                CHECK(evaluate(FRINT, input, 0, 0, control) == expected);
                machine.entryFrame()[0] = input;
                CHECK(machine.execute() && machine.entryFrame()[0] == expected);
            }
        };
        for (Word e = 0; e < 2048; ++e) {
            const Word start = e << 52;
            check(start);
            check(start + 1);
            check(start + (Word{1} << 52) - 1);
            if (e < 1023 || e >= 1075) continue;
            const Word midpoint = start + (Word{1} << (1074 - e));
            check(midpoint - 1);
            check(midpoint);
            check(midpoint + 1);
        }
    }
}

void permutations() {
    // Probe every bit of every control word independently of the SWAR implementation.
    for (Index control = 0; control < 64; ++control) {
        Machine vm(make({{GREV, a, a, {}, {}, control}, RET}));
        for (Index bit = 0; bit < 64; ++bit) {
            const Word input = Word{1} << bit;
            const Word expected = Word{1} << (bit ^ control);
            CHECK(evaluate(GREV, input, 0, 0, control) == expected);
            vm.entryFrame()[0] = ~input;
            CHECK(vm.execute() && vm.entryFrame()[0] == ~expected);
        }
    }
}

void fields() {
    for (Index width = 1; width <= 64; ++width) {
        // Construct the reference mask without a full-width shift.
        const Word sign = Word{1} << (width - 1);
        const Word low = sign | (sign - 1);
        for (Index pos = 0; pos <= 64 - width; ++pos) {
            const auto control = bitField(pos, width);
            for (Word data : {Word{0}, ones, Word{0x123456789abcdef0ULL}}) {
                const Word field = (data >> pos) & low;
                CHECK(evaluate(BFE, data, 0, 0, control) == field);
                CHECK(evaluate(SBFE, data, 0, 0, control) == ((field ^ sign) - sign));
                CHECK(evaluate(BFI, ~data, data, 0, control) ==
                      ((~data & ~(low << pos)) | ((data & low) << pos)));
            }
        }
    }
    // The pointer in a destination slot must be read before overwriting the field.
    Machine vm(make({{MOV, a, imm(globalBase + 1)}, {MOV, b, imm(0x1234)},
                     {BFI, indirect(0), indirect(0), a, {}, bitField(0, 8)}, RET}), {.budget = 4});
    CHECK(vm.execute() && vm.entryFrame()[1] == 0x1241);
}

void integers() {
    std::vector<I> code;
    std::vector<Word> expected;
    auto check = [&](Word answer, Op op, Word x, Operand y = {}, Operand z = {}, Index table = 0) {
        code.emplace_back(op, local(expected.size()), imm(x), y, z, table);
        expected.push_back(answer);
    };
    check(0, ADD, ones, imm(1));
    check(ones, SUB, 0, imm(1));
    check(high, NEG, high);
    check(0, MUL, high, imm(2));
    check(1, IADD3, ones, imm(1), imm(1));
    check(3, IMAD, high, imm(2), imm(3));
    check(high, SDIV, high, imm(ones));
    check(0, SREM, high, imm(ones));
    check(Word(-2), SDIV, -7, imm(3));
    check(ones, SREM, -7, imm(3));
    check(1, SREM, 7, imm(-3));
    check(1, UDIV, ones, imm(high));
    check(high - 1, UREM, ones, imm(high));
    check(8, AND, 9, imm(10));
    check(11, OR, 9, imm(10));
    check(3, XOR, 9, imm(10));
    check(ones - 1, NOT, 1);
    check(1, SHL, 1, imm(64));
    check(1, SHR, high, imm(ones));
    check(ones, SAR, -2, imm(65));
    check(0, POPCNT, 0);
    check(64, POPCNT, ones);
    check(64, CLZ, 0);
    check(64, CTZ, 0);
    check(5, CLZ, (high >> 5) | 17);
    check(63, CTZ, high);
    check(high, ROTL, 1, imm(ones));
    check(high | 1, ROTR, 3, imm(65));
    check(123, ROTL, 123, imm(64));
    check(high | 1, BSET, 1, imm(127));
    check(1, BCLR, high | 1, imm(ones));
    check(0, BTOG, 1, imm(64));
    check(ones, BTEST, high, imm(63));
    check(0, BTEST, 1, imm(1));
    check(8, BLSI, 24);
    check(16, BLSR, 24);
    check(0, BLSI, 0);
    check(0, BLSR, 0);
    check(0x8000, BFE, high, {}, {}, bitField(48, 16));
    check(Word(-32768), SBFE, high, {}, {}, bitField(48, 16));
    check(0xffffababffffffff, BFI, ones, imm(0x100abab), {}, bitField(32, 16));
    check(ones, SMIN, ones, imm(0));
    check(0, SMAX, ones, imm(0));
    check(0, UMIN, ones, imm(0));
    check(ones, UMAX, ones, imm(0));
    check(ones, EQ, 1, imm(1));
    check(ones, NE, 1, imm(2));
    check(ones, SLT, high, imm(0));
    check(0, ULT, high, imm(0));
    check(ones, SLE, ones, imm(0));
    check(ones, ULE, high, imm(high));
    check(22, SEL, 1, imm(22), imm(33));
    check(33, SEL, 0, imm(22), imm(33));
    // Bit i of the three inputs enumerates the binary representation of i.
    for (Index i = 0; i < 256; ++i)
        check(i * 0x0101010101010101ULL, LOP3, 0xf0f0f0f0f0f0f0f0ULL, imm(0xccccccccccccccccULL),
              imm(0xaaaaaaaaaaaaaaaaULL), i);
    code.emplace_back(RET);
    Machine vm(make(std::move(code), Index(expected.size())));
    CHECK(vm.execute());
    CHECK(std::ranges::equal(expected, vm.entryFrame()));
    for (auto op : {UDIV, SDIV, UREM, SREM}) {
        Machine bad(make({{op, a, a, imm(0)}, RET}));
        bad.entryFrame()[0] = 99;
        CHECK(bad.execute().fault == Fault::divideByZero);
        CHECK(bad.entryFrame()[0] == 99);
    }
}

void fills() {
    constexpr Word marker = 0x7ff80000ff000001ULL;
    // The last cell is a legal endpoint. Read the source once, even
    // when it or the pointer cell is part of the destination.
    for (Index width = 2; width <= maxFill; ++width) {
        Machine vm(make({{FILL, b, local(width), {}, {}, width}, RET}, width + 1), {.budget = 2});
        vm.entryFrame()[width] = marker;
        const auto result = vm.execute();
        CHECK(result && !result.remaining && vm.entryFrame()[0] == 0);
        for (Index i = 1; i <= width; ++i) CHECK(vm.entryFrame()[i] == marker);
    }
    auto self = make({{FILL, indirectAbsolute(globalBase), indirect(0), {}, {}, 3}, RET});
    self.globals = {globalBase, marker, 3};
    Machine alias(self);
    alias.entryFrame()[0] = globalBase + 1;
    CHECK(alias.execute());
    for (Index i = 0; i < 3; ++i) CHECK(alias.memory()[globalBase + i] == marker);
    constexpr Index end = globalBase + 4;
    Machine last(make({{FILL, absolute(end - 2), imm(3), {}, {}, 2}, RET}), {.words = end});
    CHECK(last.execute() && last.entryFrame()[2] == 3 && last.entryFrame()[3] == 3);
    for (Word dst : {Word(0), Word(end - 1), Word(end), ones}) {
        Machine bad(make({{FILL, indirect(0), imm(3), {}, {}, 2}, RET}), {.words = end});
        bad.entryFrame()[0] = dst;
        const auto result = bad.execute();
        CHECK(result.fault == Fault::address && result.pc == 0 && !bad.entryFrame()[3]);
    }
    Machine badSource(make({{FILL, c, indirect(0), {}, {}, 2}, RET}));
    badSource.entryFrame()[2] = 7;
    CHECK(badSource.execute().fault == Fault::address && badSource.entryFrame()[2] == 7);
    Machine exhausted(make({{FILL, a, imm(3), {}, {}, 4}, RET}), {.budget = 0});
    CHECK(exhausted.execute().fault == Fault::budget && exhausted.entryFrame()[0] == 0);
}

void indexedMemoryAccess() {
    constexpr Word marker = 0x7ff80000ff000001ULL;
    constexpr Index end = globalBase + 4;
    // Both sums wrap to the final valid cell. The store overwrites
    // one of its address inputs and the load overwrites its own base.
    Machine alias(make({{STX, imm(ones), d, imm(1), imm(marker)},
                        {LDX, a, a, imm(2), imm(ones)}, RET}), {.words = end, .budget = 3});
    alias.entryFrame()[3] = end - 1;
    alias.entryFrame()[0] = end - 2;
    auto result = alias.execute();
    CHECK(result && result.remaining == 0);
    CHECK(alias.entryFrame()[0] == marker && alias.entryFrame()[3] == marker);

    auto p = make({{STX, indirectAbsolute(globalBase), indirect(0), imm(1), indirect(1)},
                   {LDX, indirect(2), absolute(globalBase), imm(1), imm(0)}, RET});
    p.globals = {globalBase + 1, globalBase, 12, marker};
    Machine indirects(p);
    indirects.entryFrame()[0] = globalBase + 2;
    indirects.entryFrame()[1] = globalBase + 3;
    indirects.entryFrame()[2] = globalBase;
    CHECK(indirects.execute());
    CHECK(indirects.memory()[globalBase + 13] == marker && indirects.memory()[globalBase] == 12);

    for (Word invalid : {Word(0), Word(end), ones}) {
        for (I ins : {I{LDX, a, imm(invalid - 1), imm(1), imm(0)},
                      I{STX, imm(invalid), imm(0), imm(0), b},
                      I{LDX, indirect(1), imm(globalBase), imm(0), imm(0)},
                      I{STX, imm(end - 4), imm(0), imm(0), indirect(1)}}) {
            Machine vm(make({ins, RET}), {.words = end, .budget = 2});
            vm.entryFrame()[0] = marker;
            vm.entryFrame()[1] = invalid;
            const auto failure = vm.execute();
            CHECK(failure.fault == Fault::address && failure.pc == 0 && failure.remaining == 1);
            CHECK(vm.entryFrame()[0] == marker && vm.entryFrame()[1] == invalid);
        }
    }
    Machine exhausted(make({{STX, imm(globalBase), imm(0), imm(0), imm(3)}, RET}), {.budget = 0});
    CHECK(exhausted.execute().fault == Fault::budget && exhausted.entryFrame()[0] == 0);
}

void addressing() {
    Program p = make({{LEA, a, d},
                      {MOV, d, imm(5)},
                      {ADD, indirect(0), indirect(0), imm(7)},
                      {ADD, a, indirect(0), imm(2)},
                      {MOV, indirectAbsolute(globalBase), a},
                      {LEA, b, b},
                      {ADD, indirect(1), indirect(1), imm(7)},
                      {MOV, c, absolute(globalBase + 1)},
                      {CMOV, c, imm(0), imm(88)},
                      {CMOV, d, imm(2), imm(42)},
                      RET});
    p.globals = {globalBase + 1, 0};
    Machine vm(p);
    CHECK(vm.execute());
    CHECK(vm.entryFrame()[0] == 14 && vm.entryFrame()[1] == globalBase + 10);
    CHECK(vm.entryFrame()[2] == 14 && vm.entryFrame()[3] == 42);
    CHECK(vm.memory()[globalBase + 1] == 14);
    for (Word invalid : {Word(0), Word(8192), ones}) {
        for (I ins : {I{SEL, a, imm(1), imm(7), indirect(1)}, I{CMOV, a, imm(0), indirect(1)},
                      I{CMOV, indirect(1), imm(0), a}, I{LEA, a, indirect(1)}}) {
            Machine fault(make({ins, RET}));
            fault.entryFrame()[0] = 5;
            fault.entryFrame()[1] = invalid;
            CHECK(fault.execute().fault == Fault::address && fault.entryFrame()[0] == 5);
        }
    }
}

// Check all 4 * 5^3 operand combinations in a nonzero call frame. Every
// destination can alias any number of inputs. Indirect local addressing
// reaches the very last cell, while the absolute operands name globals.
void mixedAddressing() {
    constexpr Index frame = globalBase + 3, last = frame + 4;
    struct Choice {
        Operand operand;
        Index address;
        Word value;
    };
    constexpr Choice choices[]{
        {local(0), frame + 2, 11},
        {indirect(1), last, 13},
        {absolute(globalBase), globalBase, 17},
        {indirectAbsolute(globalBase + 1), globalBase + 2, 19},
        {imm(23), 0, 23},
    };
    for (const auto& dest : choices) {
        if (!dest.address) continue;
        for (const auto& x : choices)
            for (const auto& y : choices)
                for (const auto& z : choices) {
                    const I op{IMAD, dest.operand, x.operand, y.operand, z.operand};
                    Program p{{I::call(1, 2), RET, op, RET},
                              {{0, 5}, {2, 2}},
                              {17, globalBase + 2, 19},
                              0,
                              compound};
                    Machine vm(std::move(p), {.words = last + 1, .budget = 4});
                    auto input = vm.entryFrame();
                    input[2] = 11;
                    input[3] = last;
                    input[4] = 13;
                    auto before = vm.memory();
                    std::vector<Word> expected(before.begin(), before.end());
                    expected[dest.address] = x.value * y.value + z.value;
                    const auto result = vm.execute();
                    CHECK(result && result.remaining == 0);
                    CHECK(std::ranges::equal(vm.memory(), expected));
                }
    }
}

void calls() {
    Program p{
        {{MOV, d, imm(10)}, {MOV, local(4), imm(20)}, I::call(1, 2), {MOV, a, c}, RET, {ADD, a, b, c}, RET},
        {{0, 5}, {5, 3}},
        {}};
    Machine vm(p, {.words = globalBase + 5});
    CHECK(vm.execute() && vm.entryFrame()[0] == 30);
    p.functions[1].slots = 4;
    Machine overflow(p, {.words = globalBase + 5});
    CHECK(overflow.execute().fault == Fault::stack);

    Machine recur(make({I::call(0, 0), RET}, 0), {.words = globalBase, .budget = 100000, .debug = true});
    for (int k = 0; k < 2; ++k) {
        auto r = recur.execute();
        CHECK(r.fault == Fault::budget && r.pc == 0 && !r.remaining);
        CHECK(r.returns.size() == 100000 && r.returns.back() == 1);
    }
    Machine exact(make({RET}), {.budget = 1});
    Machine shortRun(make({NOP, RET}), {.budget = 1});
    CHECK(exact.execute());
    CHECK(shortRun.execute().fault == Fault::budget);
    Machine loop(make({I::jump(0)}, 0), {.budget = 3});
    CHECK(loop.execute().fault == Fault::budget);
}

void indirectControl() {
    // A function pointer from a global table, with a nonzero frame offset.
    // Both callee and caller branch dynamically after changing frames.
    Program p{{I::callIndirect(absolute(globalBase), 1),
               {JMPR, b},
               {TRAP, imm(1)},
               RET,
               {GETPC, a},
               {ADD, a, a, imm(3)},
               {JMPR, a},
               {MOV, a, imm(3)},
               RET},
              {{0, 2}, {4, 1}},
              {2}};
    Machine vm(p, {.words = globalBase + 3, .budget = 8});
    auto r = vm.execute();
    CHECK(r && r.pc == 3 && !r.remaining && vm.entryFrame()[1] == 3);
    p.functions[1].slots = 2;
    CHECK(Machine(p, {.words = globalBase + 3}).execute().fault == Fault::stack);

    for (Word value : {Word(0), Word(2), high + 1, ones}) {
        Machine pointer(make({I::callIndirect(a, 0), RET}), {.budget = 3, .debug = true});
        pointer.entryFrame()[0] = value;
        r = pointer.execute();
        CHECK(r.fault == Fault::functionPointer && r.pc == 0 && r.remaining == 2 && r.returns.empty());
    }
    Machine pointer(make({I::callIndirect(a, 0), RET}), {.budget = 3, .debug = true});
    pointer.entryFrame()[0] = 1;
    r = pointer.execute();
    CHECK(r.fault == Fault::budget && r.returns.size() == 3);

    for (Word target : {Word(2), Word(3), high + 1, ones}) {
        Machine branch({{{JMPR, a}, RET, {JMPR, a}}, {{0, 1}, {2, 1}}, {}}, {.budget = 2});
        branch.entryFrame()[0] = target;
        CHECK(branch.execute().fault == Fault::jumpTarget);
    }
    CHECK(Machine({{RET, {JMPR, imm(0)}}, {{0, 0}, {1, 0}}, {}, 1}).execute().fault == Fault::jumpTarget);
    Machine loop(make({{GETPC, a}, {JMPR, indirect(1)}}), {.budget = 4});
    loop.entryFrame()[1] = globalBase;
    CHECK(loop.execute().fault == Fault::budget);
    CHECK(Machine(make({{GETPC, indirect(0)}, RET})).execute().fault == Fault::address);
    CHECK(Machine(make({I::callIndirect(indirect(0), 0), RET})).execute().fault == Fault::address);
}

void decisions() {
    unsigned costs = 0, draws = 0;
    Machine* active = nullptr;
    SystemCall draw{[&](std::span<const Word> args) {
                        ++costs;
                        return 4 + args.size();
                    },
                    [&](std::span<Word> args) {
                        CHECK(active->execute().fault == Fault::reentry);
                        args[0] += ++draws;
                        return 9;
                    }};
    Program p{{{MOV, b, imm(100)}, {LEA, c, b}, I::sys(a, d, c, imm(1)), I::call(1, 1), RET, {TRAP, b}},
              {{0, 4}, {5, 2}},
              {}};
    Machine vm(p, {.budget = 20, .debug = true}, {draw});
    active = &vm;
    auto r = vm.execute();
    CHECK(r.fault == Fault::trap && r.pc == 5 && r.remaining == 11 && r.returns == std::vector<Index>{4});
    CHECK(vm.entryFrame()[0] == 9 && vm.entryFrame()[1] == 101);
    CHECK(vm.execute().pc == 5 && vm.invoke(1, 50).fault == Fault::trap && draws == 1 && costs == 1);
    Machine cheap(p, {.budget = 6}, {draw});
    CHECK(cheap.execute().fault == Fault::budget && cheap.failure()->remaining == 4 && draws == 1 &&
          costs == 2);
    for (Word id : {Word(1), Word(2), ones}) {
        Machine missing(p, {}, {draw, {}});
        missing.entryFrame()[3] = id;
        CHECK(missing.execute().fault == Fault::system && costs == 2);
    }
    for (auto [ptr, n] :
         {std::pair<Word, Word>{0, 1}, {8192, 1}, {8193, 0}, {8191, 2}, {1, ones}, {ones, 2}}) {
        Machine bad(make({I::sys(a, imm(0), imm(ptr), imm(n)), RET}), {}, {draw});
        CHECK(bad.execute().fault == Fault::address && costs == 2);
    }
    auto empty = make({I::sys(a, imm(0), imm(0), imm(0)), RET});
    for (auto fee : {Word(0), Word(4), Word(5), ones}) {
        unsigned ran = 0;
        Machine m(empty, {.budget = 5},
                  {{[=](auto) { return fee; },
                    [&](auto buf) {
                        CHECK(buf.empty());
                        ++ran;
                        return 77;
                    }}});
        auto status = m.execute();
        CHECK(status.fault == (fee == 4 ? Fault::none : fee == 0 ? Fault::host : Fault::budget));
        CHECK(ran == (fee == 4 || fee == 5));
    }
    for (bool meter : {false, true}) {
        Machine bad(empty, {},
                    {{[=](auto) {
                          if (meter) throw 42;
                          return 1;
                      },
                      [](auto) -> Word { throw 42; }}});
        CHECK(bad.execute().fault == Fault::host);
    }
    // Buffer writes precede status writeback, even with an aliased indirect destination.
    Machine alias(make({{LEA, a, b}, {LEA, c, a}, I::sys(indirect(0), imm(0), c, imm(2)), RET}), {},
                  {{[](auto) { return 1; },
                    [](auto buf) {
                        buf[0] = 0;
                        buf[1] = 99;
                        return 17;
                    }}});
    CHECK(alias.execute() && alias.entryFrame()[1] == 17);
}

#ifdef ADV_VM_TRACE
void nestedTrace() {
    struct Observer : Trace {
        unsigned entries = 0, steps = 0, start = 0, end = 0;
        void enter(Index, Index, Index) override { ++entries; }
        void step(Index) override { ++steps; }
        void beforeSystem(Word, Word, std::span<const Word>) override { ++start; }
        void afterSystem(Word, std::span<const Word>) override { ++end; }
    } spy;
    Machine inner(make({{MOV, a, imm(0)}, {ADD, a, a, imm(1)}, RET}));
    Machine outer(make({I::sys(a, imm(0), imm(0), imm(0)), RET}), {},
                  {{[&](auto) { return inner.execute() ? 1 : 0; },
                    [&](auto) { return inner.execute() ? 7 : 0; }}});
    Trace::current = &spy;
    CHECK(outer.execute() && outer.entryFrame()[0] == 7);
    CHECK(Trace::current == &spy && spy.entries == 1 && spy.steps == 2 && spy.start == 1 && spy.end == 1);
    Machine fail(make({{TRAP, imm(9)}}));
    CHECK(fail.execute().fault == Fault::trap && Trace::current == &spy);
    CHECK(spy.entries == 2 && spy.steps == 3);
    Trace::current = nullptr;
}
#endif

void sharedCalls() {
    struct Host {
        Word fee = 2, calls = 0;
    } state;
    const SharedCall handler{
        [](const void* p, std::span<const Word> data) -> Word {
            if (data[0] == 2) throw 42;
            return static_cast<const Host*>(p)->fee;
        },
        [](void* p, std::span<Word> data) -> Word {
            if (data[0] == 3) throw RejectCall{};
            if (data[0] == 4) throw 42;
            data[0] = data[1] = 99;
            return ++static_cast<Host*>(p)->calls;
        }};
    for (auto bad : {SharedCall{handler.cost, nullptr}, SharedCall{nullptr, handler.invoke}}) {
        try {
            CallTable malformed(std::vector{bad});
            CHECK(false);
        } catch (const std::invalid_argument&) {
        }
    }
    std::vector<SharedCall> calls(0x2813);
    calls.back() = handler;
    auto table = std::make_shared<const CallTable>(std::move(calls));
    auto program = make({I::sys(indirect(0), d, c, imm(2)), RET});
    auto run = [&](Word number, Word input, Word buffer = globalBase + 1) {
        Machine machine(program, {.budget = 3}, table, &state);
        auto f = machine.entryFrame();
        f[0] = globalBase + 2;
        f[1] = input;
        f[2] = buffer;
        f[3] = number;
        auto result = machine.execute();
        if (result) CHECK(result.remaining == 0 && f[1] == 99 && f[2] == state.calls);
        return result.fault;
    };
    CHECK(run(0x2812, 1) == Fault::none);
    CHECK(run(0, 1) == Fault::system && run(0x2813, 1) == Fault::system);
    CHECK(run(ones, 1) == Fault::system && run(0x2812, 1, 8191) == Fault::address);
    CHECK(run(0x2812, 2) == Fault::host);
    CHECK(run(0x2812, 3) == Fault::system);
    CHECK(run(0x2812, 4) == Fault::host);
    state.fee = 0;
    CHECK(run(0x2812, 1) == Fault::host && state.calls == 1);
}

void layout() {
    static_assert(Version{0x81, 0x23, 0x4567}.packed() == 0x81234567u);
    static_assert(Version::unpack(0x81234567u) == Version{0x81, 0x23, 0x4567});
    static_assert(Version{255, 255, 65535}.packed() == 0xffffffffu);
    Machine defaults(make({RET}));
    CHECK(defaults.memory()[Index(Metadata::stackEnd)] == globalBase + 512);
    CHECK(defaults.memory()[Index(Metadata::heapBegin)] == globalBase + 512);
    auto p = make({{GETSP, a}, {GETBUDGET, b}, {MOV, absolute(6), imm(999)}, I::call(1, 3), RET, RET});
    p.functions.push_back({5, 2});
    p.stackWords = 4;
    p.globals = {42, 43};
    Machine vm(p, {.budget = 8});
    auto m = vm.memory();
    CHECK(m[0] == 0 && m[1] == abiVersion && m[2] == 8192 && m[3] == 64 && m[4] == 66);
    CHECK(m[5] == 66 && m[6] == 70 && m[7] == 70 && m[8] == 8192 && m[9] == 6);
    CHECK(m[63] == 0 && m[64] == 42 && m[65] == 43);
    CHECK(vm.execute().fault == Fault::stack && m[6] == 999);
    CHECK(vm.entryFrame()[0] == 70 && vm.entryFrame()[1] == 6);
}

void validation() {
    auto reject = [](Program p, Options options = {}, std::vector<SystemCall> calls = {}) {
        try {
            Machine vm(std::move(p), options, std::move(calls));
        } catch (const std::invalid_argument&) {
            return;
        }
        CHECK(false);
    };
    // The cap counts the entire image, independently of which instructions run.
    constexpr Index cap = Options{}.maxInstructions;
    static_assert(cap == 16384);
    auto full = make(std::vector<I>(cap, NOP));
    full.code.back() = RET;
    CHECK(Machine(full).execute());
    full.functions.push_back({cap, 0});
    full.code.emplace_back(RET);
    reject(full);
    CHECK(Machine(full, {.maxInstructions = cap + 1}).execute());
    reject(make({RET}), {.maxInstructions = 0});
    reject(make({I::jump(2), NOP, RET}), {.maxInstructions = 2});
    Machine small(make({I::jump(0)}, 0), {.budget = 50, .maxInstructions = 1});
    CHECK(small.execute().fault == Fault::budget);

    reject({});
    reject(make({NOP}));
    reject(make({{GETPC, imm(0)}, RET}));
    reject(make({{JMPR}}));
    reject(make({{CALLR, a, b}, RET}));
    reject(make({I::callIndirect(a, 5), RET}));
    reject(make({I::callIndirect(a, 0)}));
    reject(make({{Op(255)}, RET}));
    reject(make({{MOV, imm(1), a}, RET}));
    reject(make({{MOV, a, {Mode(17), 1}}, RET}));
    reject(make({{LEA, a, imm(1)}, RET}));
    reject(make({{MOV, a, absolute(0)}, RET}));
    reject(make({{MOV, a, indirect(4)}, RET}));
    reject(make({{ADD, a, b}, RET}));
    reject(make({{RET, a}}));
    reject(make({{LOP3, a, b, c, d, 256}, RET}));
    for (Index bad : {0u, 1u, 65u << 8, (1u << 8) | 64, (2u << 8) | 63, (1u << 16) | 256}) {
        reject(make({{BFE, a, b, {}, {}, bad}, RET}));
        reject(make({{SBFE, a, b, {}, {}, bad}, RET}));
        reject(make({{BFI, a, b, c, {}, bad}, RET}));
    }
    for (Index width : {0u, 1u, maxFill + 1, ~Index{}})
        reject(make({{FILL, a, b, {}, {}, width}, RET}, maxFill));
    reject(make({{FILL, d, a, {}, {}, 2}, RET}));
    reject(make({{FILL, absolute(8191), imm(3), {}, {}, 2}, RET}));
    reject(make({{FILL, imm(1), a, {}, {}, 3}, RET}));
    reject(make({{FILL, b, a, c, {}, 3}, RET}));
    auto fill = make({{FILL, a, b, {}, {}, 2}, RET});
    fill.extensions = 0;
    reject(fill);
    fill.extensions = blockFill;
    reject(fill, {.enabled = allExtensions ^ blockFill});
    reject(make({{FRINT, a, b, {}, {}, 5}, RET}));
    reject(make({{FRINT, a, b, {}, {}, 256}, RET}));
    auto round = make({{FRINT, a, b, {}, {}, 4}, RET});
    round.extensions = 0;
    reject(round);
    round.extensions = integralRounding;
    reject(round, {.enabled = allExtensions ^ integralRounding});
    reject(make({{GREV, a, b, {}, {}, 64}, RET}));
    auto reverse = make({{GREV, a, b, {}, {}, 63}, RET});
    reverse.extensions = permutation;
    reject(reverse, {.enabled = allExtensions ^ permutation});
    reverse.extensions = 0;
    reject(reverse);
    auto bitProgram = make({{CTZ, a, b}, RET});
    bitProgram.extensions = bitOps;
    reject(bitProgram, {.enabled = allExtensions ^ bitOps});
    bitProgram.extensions = 0;
    reject(bitProgram);
    auto branch = make({I::branch(JSLT, a, b, 1), RET});
    branch.extensions = compareBranch;
    reject(branch, {.enabled = allExtensions ^ compareBranch});
    branch.extensions = 0;
    reject(branch);
    reject(make({I::branch(JNE, a, 1), RET}));
    reject(make({I::branch(JULE, a, b, 2), RET}));
    reject(make({I::branch(JEQ, a, b, 0)}));
    auto fpBranch = make({I::branch(JFNLT, a, b, 1), RET});
    fpBranch.extensions = compareBranch;
    reject(fpBranch);
    fpBranch.extensions = floatBranch;
    reject(fpBranch, {.enabled = allExtensions ^ floatBranch});
    reject(make({I::branch(JFNLE, a, b, 2), RET}));
    reject(make({I::branch(JFEQ, a, 1), RET}));
    auto index = make({{LDX, a, a, b, c}, {STX, a, b, c, d}, RET});
    index.extensions = 0;
    reject(index);
    index.extensions = indexedMemory;
    reject(index, {.enabled = allExtensions ^ indexedMemory});
    reject(make({{LDX, imm(1), a, b, c}, RET}));
    reject(make({{STX, a, b, c}, RET}));
    reject(make({{LDX, a, b, c, d, 1}, RET}));
    auto crossFunction = make({I::branch(JULT, a, b, 2), RET, RET});
    crossFunction.functions.push_back({2, 0});
    reject(crossFunction);
    reject(make({I::call(1, 0), RET}));
    reject(make({I::call(0, 5), RET}));
    reject(make({{SYS, imm(0), a, b, c}, RET}));
    reject(make({{SYS, a, b}, RET}));
    reject(make({RET}), {}, {{[](auto) { return 1; }, {}}});
    reject(make({RET}), {.words = 63});
    auto huge = make({RET});
    huge.stackWords = ~Index{};
    reject(huge);
    reject(make({I::jump(1)}));
    reject({{I::jump(1), RET}, {{0, 0}, {1, 0}}, {}});
    reject(make({RET}), {.words = globalBase + 3});
    auto p = make({{FSQRT, a, b}, RET});
    reject(p, {.enabled = compound});
    p.extensions = 0;
    reject(p);
}
} // namespace

int main() {
    validation();
    dispatchEquivalence();
    comparisonBranches();
    integers();
    fields();
    permutations();
    integralRounds();
    fills();
    indexedMemoryAccess();
    addressing();
    mixedAddressing();
    calls();
    indirectControl();
    decisions();
#ifdef ADV_VM_TRACE
    nestedTrace();
#endif
    sharedCalls();
    layout();
    std::cout << "VM checks passed\n";
}
