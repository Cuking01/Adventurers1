#include "vm.hpp"
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>

using namespace adventure::vm;
using enum Op;

namespace {
using I = Instruction;
constexpr auto a = local(0), b = local(1), c = local(2);
constexpr Index budget = 100000;
using Clock = std::chrono::steady_clock;

// Count actual instructions, including the loop and RET. All SYS fees here are 1.
void measure(const char* name, Program p, std::vector<SystemCall> calls = {}) {
    Machine vm(std::move(p), {.budget = budget}, std::move(calls));
    const auto run = [&] {
        auto r = vm.execute();
        if (!r) throw std::runtime_error("benchmark program failed");
        return budget - r.remaining;
    };
    const auto count = run();
    const auto reps = std::clamp(2000000u / count, 20u, 50000u);
    std::array<double, 7> samples{};
    for (auto& ns : samples) {
        const auto start = Clock::now();
        for (Index i = 0; i < reps; ++i)
            if (run() != count) throw std::runtime_error("unstable instruction count");
        ns = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / reps;
    }
    std::ranges::sort(samples);
    const auto median = samples[samples.size() / 2];
    std::cout << std::left << std::setw(22) << name << std::right << std::setw(8) << count << std::fixed
              << std::setprecision(2) << std::setw(15) << median / 1000 << std::setw(15) << median / count
              << '\n';
}

// Repeat the same work 96,000 times. Include 3,000 loop-control instructions.
// Local 0 has absolute address 1. Reset the input each run to avoid input drift.
void bench(const char* name, I operation, Operand seed = fp(1.5)) {
    Program p{{{MOV, a, seed}, {MOV, b, imm(1)}, {MOV, c, imm(1500)}}, {{0, 3}}, {}, 0, allExtensions};
    p.code.insert(p.code.end(), 64, operation);
    p.code.emplace_back(SUB, c, c, imm(1));
    p.code.push_back(I::branch(JNZ, c, 3));
    p.code.emplace_back(RET);
    measure(name, std::move(p));
}
} // namespace

int main() {
    std::cout << "case                     steps    us/decision        ns/step\n";
    measure("entry + RET", {{RET}, {{0, 0}}, {}});
    bench("ADD local", {ADD, a, a, b});
    bench("ADD indirect", {ADD, indirect(1), indirect(1), imm(1)});
    bench("LOP3", {LOP3, a, b, a, imm(7), 0xca});
    bench("FADD", {FADD, a, a, fp(.5)});
    bench("FMAD", {FMAD, a, a, fp(.99999), fp(.000001)});
    bench("FDIV", {FDIV, a, a, fp(1.000001)});
    bench("FDIV subnormal", {FDIV, a, a, fp(1.000001)}, imm(0x0008000000000000ULL));
    bench("FSQRT", {FSQRT, a, fp(2)});
    bench("FMIN NaN", {FMIN, a, a, imm(0x7ff0000000000001ULL)});
    // Five proposals. SYS reads the priority of a slot, ties keep the earlier one.
    Program team{{{MOV, a, imm(0)}, {MOV, c, imm(0)}}, {{0, 5}}, {}};
    for (Index slot = 1; slot <= 5; ++slot) {
        const auto next = Index(team.code.size() + 6);
        team.code.emplace_back(MOV, local(3), imm(slot));
        team.code.push_back(I::sys(0, 2));
        team.code.emplace_back(ULT, b, a, c);
        team.code.push_back(I::branch(JZ, b, next));
        team.code.emplace_back(MOV, a, c);
        team.code.emplace_back(MOV, local(4), imm(slot));
    }
    team.code.emplace_back(RET);
    measure("5 proposals + SYS", std::move(team), {{1, 1, 1, [](auto args, auto out) {
                                                        out[0] = args[0] % 4;
                                                        return true;
                                                    }}});
}
