#include "vm.hpp"
#include <cfenv>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

using namespace adventure::vm;
using enum Op;
#define CHECK(expr)                                                                                        \
    do {                                                                                                   \
        if (!(expr))                                                                                       \
            throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr);        \
    } while (false)

namespace {
constexpr Word sign = Word(1) << 63, inf = 0x7ff0000000000000, negInf = sign | inf;
constexpr Word qnan = 0x7ff8000000000000, snan = inf + 1, payload = qnan + 123;
constexpr Word yes = ~Word(0);
constexpr auto d = local(0);

void vectors() {
    auto check = [](Word expected, Op op, Operand a, Operand b = {}, Operand c = {}) {
        Machine vm({{{op, d, a, b, c}, RET}, {{0, 1}}, {}, 0, allExtensions}, {.words = globalBase + 1});
        CHECK(vm.execute());
        if (vm.entryFrame()[0] != expected) {
            std::cerr << "op " << unsigned(op) << std::hex << " expected " << expected << " actual "
                      << vm.entryFrame()[0] << '\n';
            CHECK(false);
        }
    };
    check(fp(1).value, FADD, fp(1), fp(0x1p-53));
    check(sign, FADD, fp(-0.), fp(-0.));
    check(0, FSUB, fp(-0.), fp(-0.));
    check(qnan, FSUB, imm(inf), imm(inf));
    check(qnan, FADD, imm(negInf), imm(inf));
    check(inf, FMUL, fp(0x1.fffffffffffffp1023), fp(2));
    check(0x0008000000000000, FMUL, fp(0x1p-1022), fp(.5));
    check(2, FADD, imm(1), imm(1));
    check(sign, FDIV, imm(sign | 1), fp(2));
    check(negInf, FDIV, fp(-1), fp(0));
    check(qnan, FDIV, fp(-0.), fp(-0.));
    check(qnan, FDIV, imm(inf), imm(negInf));
    check(sign, FDIV, fp(1), imm(negInf));
    check(qnan, FMUL, imm(inf), fp(0));
    check(0, FMAD, fp(1 + 0x1p-27), fp(1 - 0x1p-27), fp(-1));
    check(qnan, FMAD, fp(0x1p1023), fp(2), imm(negInf));
    check(0x3ff6a09e667f3bcd, FSQRT, fp(2));
    check(sign, FSQRT, fp(-0.));
    check(qnan, FSQRT, fp(-1));
    check(inf, FSQRT, imm(inf));
    check(yes, FEQ, fp(-0.), fp(0));
    check(0, EQ, fp(-0.), fp(0));
    check(yes, FLE, imm(inf), imm(inf));
    check(yes, FLT, imm(negInf), fp(-1));
    for (auto n : {snan, payload, sign | snan, sign | payload}) {
        check(n, MOV, imm(n));
        check(n ^ sign, FNEG, imm(n));
        check(n & ~sign, FABS, imm(n));
        check(qnan, FADD, imm(n), fp(2));
        check(qnan, FSQRT, imm(n));
        for (auto op : {FEQ, FLT, FLE})
            check(0, op, imm(n), imm(n));
        for (auto op : {FMIN, FMAX}) {
            check(0, op, imm(n), fp(0));
            check(sign, op, fp(-0.), imm(n));
            check(qnan, op, imm(n), imm(payload));
            check(op == FMIN ? sign : 0, op, fp(0), fp(-0.));
            check(op == FMIN ? sign : 0, op, fp(-0.), fp(0));
            check(op == FMIN ? negInf : inf, op, imm(inf), imm(negInf));
        }
    }
    constexpr Word cases[]{negInf, fp(-1).value, sign | 1, sign, 0, 1, fp(1).value, inf, snan, payload};
    for (unsigned i = 0; i < 10; ++i) {
        check(yes, FTEST, imm(cases[i]), imm(1u << i));
        check(0, FTEST, imm(cases[i]), imm(~(Word(1) << i)));
    }
    check(fp(-0x1p63).value, I2F, imm(sign));
    check(fp(0x1p64).value, U2F, imm(yes));
    check(fp(0x1p53).value, U2F, imm((Word(1) << 53) + 1));
    check(sign, F2I, fp(-0x1p63));
    check(Word(-2), F2I, fp(-2.99));
    check(0, F2U, fp(-.5));
    check(yes - 2047, F2U, fp(0x1.fffffffffffffp63));
    for (auto op : {F2I, F2U}) {
        for (auto value : {inf, negInf, snan, payload, fp(op == F2I ? 0x1p63 : 0x1p64).value,
                           fp(op == F2I ? -0x1.0000000000001p63 : -1.).value}) {
            Machine vm({{{op, d, imm(value)}, RET}, {{0, 1}}, {}}, {.words = globalBase + 1});
            vm.entryFrame()[0] = 55;
            CHECK(vm.execute().fault == Fault::conversion && vm.entryFrame()[0] == 55);
        }
    }
}

void environment() {
    std::fenv_t saved;
    CHECK(std::fegetenv(&saved) == 0);
    CHECK(std::fesetenv(FE_DFL_ENV) == 0);
    CHECK(std::fesetround(FE_UPWARD) == 0);
    CHECK(std::feraiseexcept(FE_INVALID) == 0);
    const int flags = std::fetestexcept(FE_ALL_EXCEPT);
    CHECK(flags & FE_INVALID);
#if defined(__x86_64__) || defined(_M_X64)
    const auto original = _mm_getcsr();
    _mm_setcsr(original | 0x8040);
    const auto caller = _mm_getcsr();
#elif defined(__aarch64__) && !defined(_MSC_VER)
    auto control = [] {
        Word bits;
        asm volatile("mrs %0, fpcr" : "=r"(bits) : : "memory");
        return bits;
    };
    // Caller enables flush-to-zero and default NaNs.
    const Word caller = control() | (Word{3} << 24);
    asm volatile("msr fpcr, %0" : : "r"(caller) : "memory");
#endif
    auto restored = [&] {
        CHECK(std::fegetround() == FE_UPWARD);
        CHECK(std::fetestexcept(FE_ALL_EXCEPT) == flags);
#if defined(__x86_64__) || defined(_M_X64)
        CHECK(_mm_getcsr() == caller);
#elif defined(__aarch64__) && !defined(_MSC_VER)
        CHECK(control() == caller);
#endif
    };
    for (auto op : {RET, TRAP}) {
        auto checkGuard = [](auto) {
            CHECK(std::fegetround() == FE_TONEAREST);
            CHECK(std::fetestexcept(FE_ALL_EXCEPT) == 0);
#if defined(__aarch64__) && !defined(_MSC_VER)
            Word bits;
            asm volatile("mrs %0, fpcr" : "=r"(bits) : : "memory");
            CHECK(bits == 0);
#endif
            CHECK(std::feraiseexcept(FE_DIVBYZERO) == 0);
            CHECK(std::fesetround(FE_DOWNWARD) == 0);
            return Word{1};
        };
        SystemCall poll{checkGuard, checkGuard};
        Machine vm({{Instruction::sys(d, imm(0), imm(0), imm(0)),
                     {FADD, d, fp(1), fp(0x1.8p-53)},
                     {op, op == RET ? Operand{} : d}},
                    {{0, 1}},
                    {}},
                   {}, {poll});
        CHECK(vm.execute().fault == (op == RET ? Fault::none : Fault::trap));
        CHECK(vm.entryFrame()[0] == 0x3ff0000000000001);
        restored();
    }
    Machine limited({{Instruction::jump(0)}, {{0, 0}}, {}}, {.budget = 2});
    CHECK(limited.execute().fault == Fault::budget);
    restored();
    vectors();
    restored();
#if defined(__x86_64__) || defined(_M_X64)
    _mm_setcsr(original);
#endif
    CHECK(std::fesetenv(&saved) == 0);
}

// Use raw input bits including NaNs and subnormals. Compare the entire binary
// stream as hexadecimal words with --dump, or use a compact digest for normal runs.
void corpus(bool dump) {
    Program p{{}, {{0, 20}}, {}, 0, allExtensions};
    unsigned i = 3;
    for (auto op : {FADD, FSUB, FMUL, FDIV, FMIN, FMAX, FEQ, FLT, FLE})
        p.code.emplace_back(op, local(i++), local(0), local(1));
    p.code.emplace_back(FMAD, local(i++), local(0), local(1), local(2));
    for (auto op : {FSQRT, I2F, U2F, FNEG, FABS})
        p.code.emplace_back(op, local(i++), local(0));
    p.code.emplace_back(RET);
    Machine vm(std::move(p));
    std::mt19937_64 rng(12345);
    Word digest = 0;
    auto cells = vm.entryFrame();
    for (int k = 0; k < 10000; ++k) {
        for (auto& input : cells.first(3))
            input = rng();
        CHECK(vm.execute());
        for (auto bits : cells.subspan(3, i - 3)) {
            digest = std::rotl(digest, 7) ^ bits;
            if (dump) std::cout << std::hex << bits << '\n';
        }
    }
    CHECK(digest == 0xc508197fe041ef24ULL);
    std::cout << "VM floating-point digest " << std::hex << digest << '\n';
}
} // namespace

int main(int argc, char** argv) {
    environment();
    corpus(argc > 1 && std::string(argv[1]) == "--dump");
}
