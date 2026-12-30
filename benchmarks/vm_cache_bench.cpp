#include "vm.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string_view>

namespace {
using namespace adventure::vm;
using enum Op;
using I = Instruction;
using Clock = std::chrono::steady_clock;

constexpr Index work = 98304;
constexpr Index budget = 100000;
constexpr Index words = 8192;
constexpr int pairs = 12;
constexpr int rounds = 9;

enum class Pattern { sequential, chase, gather, jumps, combined, integerMix, arithmeticMix };
struct Case {
    const char* name;
    Pattern pattern;
    Index blocks;
    Index spacing = 1;
    bool shuffled = true;
    bool singlePass = false;

    Index width() const { return pattern == Pattern::combined ? 2 : 1; }
    Index passes() const { return singlePass ? 1 : work / (width() * blocks); }
    Index steps() const { return 4 + passes() * (width() * blocks + 2); }
};

// Exercise dispatch and instruction cache pressure without adding data
// cache misses. The wider mix includes divisions, conversions and floats.
// Keep the opcode set usable on VMs predating the bit-field extensions.
I arithmetic(std::mt19937& gen, bool wide) {
    constexpr auto r = local(0), x = imm(0x3fe0000000000000ULL), y = imm(7);
    static constexpr I operations[]{
        {MOV, r, x}, {ADD, r, r, y}, {SUB, r, r, y}, {MUL, r, r, y}, {NEG, r, r},
        {AND, r, r, y}, {OR, r, r, x}, {XOR, r, r, y}, {NOT, r, r}, {SHL, r, r, y},
        {SHR, r, r, y}, {SAR, r, r, y}, {SEL, r, r, x, y}, {IMAD, r, r, y, x},
        {IADD3, r, r, x, y}, {LOP3, r, x, r, y, 0x96},
        {SDIV, r, r, y}, {UDIV, r, r, y}, {SREM, r, r, y}, {UREM, r, r, y},
        {CMOV, r, r, x}, {SLT, r, r, y}, {ULT, r, r, x}, {SLE, r, r, x}, {ULE, r, r, y},
        {EQ, r, r, x}, {NE, r, r, y}, {SMIN, r, r, x}, {SMAX, r, r, y},
        {UMIN, r, r, x}, {UMAX, r, r, y}, {FADD, r, r, x}, {FSUB, r, r, x},
        {FMUL, r, r, x}, {FDIV, r, r, x}, {FMAD, r, r, x, x}, {I2F, r, r}, {U2F, r, r},
        {FEQ, r, r, x}, {FLT, r, r, x}, {FLE, r, r, x}, {FMIN, r, r, x}, {FMAX, r, r, x},
        {FSQRT, r, r}, {FABS, r, r}, {FNEG, r, r}
    };
    static_assert(std::size(operations) == 46 && operations[15].op == LOP3);
    return operations[gen() % (wide ? std::size(operations) : 16)];
}

// Each VM has a separate 64 KiB data array. All randomness is generated
// before timing. Slot 0 holds the pointer or accumulator, slot 1 the counter.
Program make(const Case& test, unsigned seed) {
    std::mt19937 gen(seed);
    Program p{{}, {{0, 2}}, {}, 0, compound};
    if (test.pattern == Pattern::arithmeticMix) p.extensions |= numeric | squareRoot;
    p.globals.resize(words - globalBase - 2);
    const bool chase = test.pattern == Pattern::sequential || test.pattern == Pattern::chase;
    const bool jumps = test.pattern == Pattern::jumps || test.pattern == Pattern::combined;
    const Index blockSize = test.width();
    const Index passes = test.passes();
    if (!passes || test.steps() > budget) throw std::logic_error("invalid loop length");

    if (chase) {
        // A single cycle: no short cycles, and each next address depends on the previous read.
        std::vector<Index> order(p.globals.size());
        std::iota(order.begin(), order.end(), globalBase);
        if (test.pattern == Pattern::chase) std::shuffle(order.begin(), order.end(), gen);
        for (Index i = 0; i < order.size(); ++i)
            p.globals[order[i] - globalBase] = order[(i + 1) % order.size()];
    } else {
        // Even addresses contain immutable pointers to odd data cells on
        // unrelated cache lines. Writes never damage pointers.
        for (Index i = 0; i < p.globals.size(); i += 2)
            p.globals[i] = globalBase + 1 + 2 * (gen() % (p.globals.size() / 2));
    }
    auto ptr = [&] { return indirectAbsolute(globalBase + 2 * (gen() % ((p.globals.size() + 1) / 2))); };
    std::vector<Index> order(test.blocks);
    for (Index i = 0; i < test.blocks; ++i)
        order[i] = 3 + (i * test.spacing + gen() % test.spacing) * blockSize;
    if (jumps && test.shuffled) std::shuffle(order.begin(), order.end(), gen);
    const Index tail = 3 + test.blocks * test.spacing * blockSize;
    p.code.reserve(tail + 3);
    p.code.assign(tail, NOP);
    p.code[0] = {MOV, local(0), imm(globalBase)};
    p.code[1] = {MOV, local(1), imm(passes)};
    p.code[2] = I::jump(order.front());
    for (Index i = 0; i < test.blocks; ++i) {
        auto pc = order[i];
        if (chase)
            p.code[pc] = {MOV, local(0), indirect(0)};
        else if (test.pattern == Pattern::integerMix || test.pattern == Pattern::arithmeticMix)
            p.code[pc] = arithmetic(gen, test.pattern == Pattern::arithmeticMix);
        else if (test.pattern != Pattern::jumps)
            p.code[pc++] = {IADD3, ptr(), ptr(), ptr(), ptr()};
        if (jumps) p.code[pc] = I::jump(i + 1 == test.blocks ? tail : order[i + 1]);
    }
    p.code.emplace_back(SUB, local(1), local(1), imm(1));
    p.code.push_back(I::branch(JNZ, local(1), order.front()));
    p.code.emplace_back(RET);
    return p;
}

void measure(Case test, Index limit = Options{}.maxInstructions) {
    auto program = make(test, 17);
    const auto size = program.code.size();
    const Options options{.words = words, .budget = budget, .maxInstructions = limit};
    Machine a(std::move(program), options);
    Machine b(make(test, 29), options);
    auto run = [&](Machine& vm) {
        const auto r = vm.execute();
        if (!r || budget - r.remaining != test.steps())
            throw std::runtime_error("benchmark execution failed");
        return budget - r.remaining;
    };
    auto count = run(a);
    if (run(b) != count) throw std::runtime_error("mismatched paths");
    auto time = [&](bool alternate) {
        const auto start = Clock::now();
        for (int i = 0; i < 2 * pairs; ++i) {
            const bool useB = alternate ? i % 2 : i >= pairs;
            if (run(useB ? b : a) != count) throw std::runtime_error("unstable path");
        }
        return std::chrono::duration<double, std::nano>(Clock::now() - start).count() / (2 * pairs * count);
    };
    std::array<double, rounds> grouped{}, alternating{};
    for (int i = 0; i < rounds; ++i) {
        if (i % 2) alternating[i] = time(true);
        grouped[i] = time(false);
        if (!(i % 2)) alternating[i] = time(true);
    }
    std::ranges::sort(grouped);
    std::ranges::sort(alternating);
    const double g = grouped[rounds / 2], alt = alternating[rounds / 2];
    std::cout << std::left << std::setw(24) << test.name << std::right << std::setw(9) << size
              << std::setw(9) << count << std::fixed << std::setprecision(2) << std::setw(13) << g
              << std::setw(13) << alt << std::setw(11) << alt / g << std::setw(13) << alt * count / 1000
              << std::endl;
}
} // namespace

int main(int argc, char** argv) {
    using enum Pattern;
    std::cout << "case                       static    steps   group ns/i     A/B ns/i      ratio    A/B us/run\n";
    // Three setup and three loop/return instructions count against the cap.
    constexpr Index body = 16384 - 6;
    for (bool once : {true, false}) {
        measure({"random chase", chase, body, 1, true, once});
        measure({"4 indirect", gather, body, 1, true, once});
        measure({"ordered JMP", jumps, body, 1, false, once});
        measure({"shuffled JMP", jumps, body, 1, true, once});
        measure({"4 indirect + random JMP", combined, body / 2, 1, true, once});
        measure({"16 common opcodes", integerMix, body, 1, true, once});
        measure({"46 varied opcodes", arithmeticMix, body, 1, true, once});
    }
    if (argc == 2 && std::string_view(argv[1]) == "--limit-only") return 0;

    measure({"sequential chase", sequential, 128});
    measure({"random chase", chase, 128});
    measure({"4 indirect", gather, 1024});
    // Only the original oversized stress cases opt out of the default limit.
    constexpr Index stress = work * 8 + 6;
    measure({"4 indirect", gather, work}, stress);
    measure({"ordered JMP", jumps, work, 1, false}, stress);
    measure({"1 pass shuffled JMP", jumps, 19660, 1, true, true}, stress);
    measure({"1 pass indirect + JMP", combined, 9830, 1, true, true}, stress);
    measure({"shuffled JMP", jumps, work}, stress);
    measure({"4 indirect + random JMP", combined, work / 2}, stress);
    measure({"sparse shuffled JMP", jumps, work, 8}, stress);
    measure({"sparse indirect + JMP", combined, work / 2, 8}, stress);
}
