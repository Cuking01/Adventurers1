#include "vm.hpp"
#include <algorithm>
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

void addressing() {
    Program p = make({{LEA, a, d},
                      {MOV, d, imm(5)},
                      {ADD, indirect(0), indirect(0), imm(7)},
                      {ADD, a, indirect(0), imm(2)},
                      {MOV, indirectAbsolute(1), a},
                      {LEA, b, b},
                      {ADD, indirect(1), indirect(1), imm(7)},
                      {MOV, c, absolute(2)},
                      {CMOV, c, imm(0), imm(88)},
                      {CMOV, d, imm(2), imm(42)},
                      RET});
    p.globals = {2, 0};
    Machine vm(p);
    CHECK(vm.execute());
    CHECK(vm.entryFrame()[0] == 14 && vm.entryFrame()[1] == 11);
    CHECK(vm.entryFrame()[2] == 14 && vm.entryFrame()[3] == 42);
    CHECK(vm.memory()[2] == 14);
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

void calls() {
    Program p{
        {{MOV, d, imm(10)}, {MOV, local(4), imm(20)}, I::call(1, 2), {MOV, a, c}, RET, {ADD, a, b, c}, RET},
        {{0, 5}, {5, 3}},
        {}};
    Machine vm(p, {.words = 6});
    CHECK(vm.execute() && vm.entryFrame()[0] == 30);
    p.functions[1].slots = 4;
    Machine overflow(p, {.words = 6});
    CHECK(overflow.execute().fault == Fault::stack);

    Machine recur(make({I::call(0, 0), RET}, 0), {.words = 1, .budget = 100000, .debug = true});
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
    Program p{{I::callIndirect(absolute(1), 1), {JMPR, b}, {TRAP, imm(1)}, RET,
               {GETPC, a}, {ADD, a, a, imm(3)}, {JMPR, a}, {MOV, a, imm(3)}, RET},
              {{0, 2}, {4, 1}}, {2}};
    Machine vm(p, {.words = 4, .budget = 8});
    auto r = vm.execute();
    CHECK(r && r.pc == 3 && !r.remaining && vm.entryFrame()[1] == 3);
    p.functions[1].slots = 2;
    CHECK(Machine(p, {.words = 4}).execute().fault == Fault::stack);

    Machine pointer(make({I::callIndirect(a, 0), RET}), {.budget = 3, .debug = true});
    for (Word value : {Word(0), Word(2), high + 1, ones}) {
        pointer.entryFrame()[0] = value;
        r = pointer.execute();
        CHECK(r.fault == Fault::functionPointer && r.pc == 0 && r.remaining == 2 && r.returns.empty());
    }
    pointer.entryFrame()[0] = 1;
    r = pointer.execute();
    CHECK(r.fault == Fault::budget && r.returns.size() == 3);

    Machine branch({{{JMPR, a}, RET, {JMPR, a}}, {{0, 1}, {2, 1}}, {}}, {.budget = 2});
    for (Word target : {Word(2), Word(3), high + 1, ones}) {
        branch.entryFrame()[0] = target;
        CHECK(branch.execute().fault == Fault::jumpTarget);
    }
    CHECK(Machine({{RET, {JMPR, imm(0)}}, {{0, 0}, {1, 0}}, {}, 1}).execute().fault == Fault::jumpTarget);
    Machine loop(make({{GETPC, a}, {JMPR, indirect(1)}}), {.budget = 4});
    loop.entryFrame()[1] = 1;
    CHECK(loop.execute().fault == Fault::budget);
    CHECK(Machine(make({{GETPC, indirect(0)}, RET})).execute().fault == Fault::address);
    CHECK(Machine(make({I::callIndirect(indirect(0), 0), RET})).execute().fault == Fault::address);
}

void decisions() {
    // Host stream persists across aborted decisions. The first decision traps
    // inside a helper after writing the output, the second returns normally.
    unsigned draws = 0;
    Machine* active = nullptr;
    SystemCall draw{1, 1, 5, [&](auto args, auto result) {
                        CHECK(active->execute().fault == Fault::reentry);
                        result[0] = args[0] + (++draws);
                        return true;
                    }};
    Program p{{{ADD, absolute(1), absolute(1), imm(1)},
               {MOV, b, imm(100)},
               I::sys(0, 0),
               {EQ, c, absolute(1), imm(1)},
               I::branch(JZ, c, 6),
               I::call(1, 1),
               RET,
               {TRAP, absolute(1)}},
              {{0, 3}, {7, 0}},
              {0}};
    Machine vm(p, {.budget = 20, .debug = true}, {draw});
    active = &vm;
    auto r = vm.execute();
    CHECK(r.fault == Fault::trap && r.trapCode == 1 && r.pc == 7 && r.remaining == 9);
    CHECK(r.returns == std::vector<Index>{6} && draws == 1 && vm.memory()[1] == 1);
    CHECK(vm.execute() && vm.entryFrame()[0] == 102 && draws == 2 && vm.memory()[1] == 2);
    Machine cheap(p, {.budget = 6}, {draw});
    CHECK(cheap.execute().fault == Fault::budget && draws == 2);
    for (bool throws : {false, true}) {
        SystemCall error{0, 1, 1, [throws](auto, auto result) {
                             result[0] = 888;
                             if (throws) throw std::runtime_error("host error");
                             return false;
                         }};
        Machine bad(make({I::sys(0, 0), RET}), {}, {error});
        CHECK(bad.execute().fault == Fault::system && bad.entryFrame()[0] == 0);
    }
    // An unselected proposal is skipped without changing the incumbent on ties.
    Machine team(make({{MOV, a, imm(0)},
                       {MOV, b, imm(0)},
                       {MOV, c, imm(1)},
                       I::sys(0, 1),
                       {ULT, d, a, b},
                       I::branch(JZ, d, 8),
                       {MOV, a, b},
                       {MOV, local(4), c},
                       {ADD, c, c, imm(1)},
                       {ULE, d, c, imm(5)},
                       I::branch(JNZ, d, 3),
                       RET},
                      5),
                 {}, {{1, 1, 3, [](auto args, auto out) {
                           constexpr Word priorities[]{1, 3, 0, 3, 2};
                           out[0] = priorities[args[0] - 1];
                           return true;
                       }}});
    CHECK(team.execute() && team.entryFrame()[4] == 2);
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
    reject(make({I::call(1, 0), RET}));
    reject(make({I::call(0, 5), RET}));
    reject(make({I::sys(0, 0), RET}));
    reject(make({I::sys(0, 4), RET}), {}, {{0, 1, 1, [](auto, auto) { return true; }}});
    reject(make({I::jump(1)}));
    reject({{I::jump(1), RET}, {{0, 0}, {1, 0}}, {}});
    reject(make({RET}), {.words = 4});
    auto p = make({{FSQRT, a, b}, RET});
    reject(p, {.enabled = compound});
    p.extensions = 0;
    reject(p);
}
} // namespace

int main() {
    validation();
    integers();
    addressing();
    calls();
    indirectControl();
    decisions();
    std::cout << "VM checks passed\n";
}
