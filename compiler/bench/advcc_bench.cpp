#include "advcc/runtime.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {
namespace vm = adventure::vm;
using vm::Word;
using Clock = std::chrono::steady_clock;

struct Workload {
    const char* name;
    const char* script;
    Word (*reference)(Word, Word);
};

// The host computes expected values independently, outside the timed loop.
// Script U and host Word are both unsigned 64-bit integers.
constexpr Workload workloads[]{
    {"select", R"cpp(
        U decide(U x, U y) {
            U mask = (x ^ y) * 17;
            return (x & mask) | (y & ~mask);
        }
    )cpp",
     [](Word x, Word y) {
         const Word diff = x ^ y;
         return y ^ (diff & (17 * diff));
     }},
    {"branches", R"cpp(
        U decide(U x, U y) {
            U total = x;
            for (U i = 0; i < 12 + (y & 15); ++i) {
                U lane = (x + i * 17) ^ (y >> i);
                if (lane & 1) total += 3 * lane;
                else total ^= lane + total * 5;
            }
            return total;
        }
    )cpp",
     [](Word x, Word y) {
         Word acc = x;
         for (Word left = 12 + y % 16; left; --left) {
             Word value = x ^ y;
             acc = value % 2 ? acc + value * 3 : acc ^ (5 * acc + value);
             x += 17;
             y >>= 1;
         }
         return acc;
     }},
    {"helpers", R"cpp(
        U byteAt(U word, U shift) { return (word >> shift) & 255; }
        U advance(U value, U a, U b) { return value * 33 + (a ^ b); }
        U decide(U x, U y) {
            U state = y;
            for (U i = 0; i < 64; i += 8)
                state = advance(state, byteAt(x, i), byteAt(y, i));
            return state;
        }
    )cpp",
     [](Word x, Word y) {
         Word bytes = x ^ y;
         for (int i = 0; i < 8; ++i) {
             y = (y << 5) + y + bytes % 256;
             bytes >>= 8;
         }
         return y;
     }},
    {"records", R"cpp(
        struct Pair { U x, y; };
        struct State { Pair p[2]; };
        U decide(U x, U y) {
            State state{{{x, y}, {y, x}}};
            for (U i = 0; i < 8; ++i) {
                Pair old = state.p[1];
                state.p[1] = state.p[0];
                state.p[0].x = old.x * 3 + state.p[1].y;
                state.p[0].y = old.y ^ (state.p[1].x + i);
            }
            return state.p[0].x + state.p[1].y;
        }
    )cpp",
     [](Word x, Word y) {
         Word prevX = y, prevY = x;
         for (Word i = 0; i < 8; ++i) {
             const Word nextX = 3 * prevX + y, nextY = (x + i) ^ prevY;
             prevX = std::exchange(x, nextX);
             prevY = std::exchange(y, nextY);
         }
         return x + prevY;
     }},
    {"indexed", R"cpp(
        U decide(U x, U y) {
            U table[8] = {};
            for (U i = 0; i < 8; ++i)
                table[i] = ((x >> (8 * i)) & 255) + 3 * i;
            U answer = 0;
            for (U i = 0; i < 16; ++i)
                answer = answer * 17 + table[(y >> (i * 3)) & 7];
            return answer;
        }
    )cpp",
     [](Word x, Word y) {
         Word acc = 0;
         for (int i = 0; i < 16; ++i) {
             Word index = y % 8;
             acc = 17 * acc + (x >> (8 * index)) % 256 + index * 3;
             y >>= 3;
         }
         return acc;
     }},
    {"virtual", R"cpp(
        struct Transform {
            U bias = 0;
            virtual U apply(U value) const = 0;
        };
        struct Add final : Transform {
            U apply(U value) const override { return value + 3 * bias; }
        };
        struct Mix final : Transform {
            U apply(U value) const override { return (value ^ bias) * 5; }
        };
        U decide(U x, U y) {
            Add left;
            Mix right;
            left.bias = x;
            right.bias = y;
            U value = y;
            for (U i = 0; i < 8; ++i) {
                Transform* choice = &left;
                if ((x >> i) & 1) choice = &right;
                value = choice->apply(value);
            }
            return value;
        }
    )cpp",
     [](Word x, Word y) {
         Word value = y;
         for (Word bit = 1; bit < 256; bit *= 2)
             value = (x & bit) ? 5 * (value ^ y) : value + 3 * x;
         return value;
     }},
    {"fp64", R"cpp(
        U decide(U x, U y) {
            double a = static_cast<double>(x & 65535);
            double b = static_cast<double>(y & 65535);
            for (U i = 0; i < 12; ++i) {
                a = a * 0.5 + b;
                b = b * 0.5 + static_cast<double>(i);
            }
            return static_cast<U>(a * 4096.0);
        }
    )cpp",
     [](Word x, Word y) {
         // With 12 fractional bits every division by two below is exact.
         Word a = (x % 65536) << 12, b = (y % 65536) << 12;
         for (Word i = 0; i < 12; ++i) {
             a = a / 2 + b;
             b = b / 2 + (i << 12);
         }
         return a;
     }},
};

struct Sample {
    std::array<Word, 2> args;
    Word expected;
};
using Batch = std::array<Sample, 256>;

Batch examples(const Workload& work) {
    constexpr Word all = ~Word(0), high = Word(1) << 63;
    Batch samples{};
    std::size_t pos = 0;
    auto add = [&](Word x, Word y) { samples[pos++] = {{x, y}, work.reference(x, y)}; };
    add(0, 0);
    add(all, 0);
    add(0, all);
    add(all, all);
    add(high, 1);
    add(1, high);
    std::mt19937_64 rng(0xadcc);
    while (pos < samples.size()) {
        Word x = rng(), y = rng();
        add(x, y);
    }
    return samples;
}

template <class F> double medianNs(Word reps, F run) {
    std::array<double, 7> times;
    for (double& ns : times) {
        const auto start = Clock::now();
        for (Word i = 0; i < reps; ++i)
            run();
        ns = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / double(reps);
    }
    std::ranges::sort(times);
    return times[times.size() / 2];
}

void measure(const Workload& work, const Batch& samples, unsigned level, bool checkOnly) {
    const advcc::Source source{std::string(work.name) + ".cpp",
                               std::string("using U = unsigned long long;\n") + work.script};
    advcc::CompileOptions options;
    options.optimization = level;
    auto build = [&] { return advcc::buildImage(advcc::compile(source, options), level != 0); };
    auto image = build();
    using advcc::ir::Type;
    if (image.result != Type::u64 || image.arguments.size() != 2 || image.arguments[0] != Type::u64 ||
        image.arguments[1] != Type::u64)
        throw std::runtime_error("expected U decide(U, U)");
    const auto instructions = image.program.code.size();
    const vm::Options limits{};
    advcc::Instance instance(std::move(image), limits);
    if (!instance.initialize()) throw std::runtime_error("initializer failed");

    auto run = [&] {
        Word cost = 0;
        for (const auto& input : samples) {
            const auto result = instance.run(input.args);
            if (!result || instance.result() != input.expected) {
                auto [x, y] = input.args;
                std::string detail = "decide(" + std::to_string(x) + ", " + std::to_string(y) + ")";
                if (!result)
                    throw std::runtime_error(detail + " VM fault " + std::to_string(int(result.fault)) +
                                             " at PC " + std::to_string(result.pc));
                throw std::runtime_error(detail + " expected " + std::to_string(input.expected) + ", got " +
                                         std::to_string(instance.result().value()));
            }
            cost += limits.budget - result.remaining;
        }
        return cost;
    };
    const Word cost = run(); // warm the VM and verify every result
    if (!cost) throw std::runtime_error("zero budget consumption");
    auto repeat = [&] {
        if (run() != cost) throw std::runtime_error("inconsistent budget consumption");
    };
    repeat();
    std::cout << work.name << "\tO" << level << '\t' << instructions << '\t' << cost << '\t'
              << double(cost) / samples.size();
    if (!checkOnly) {
        const auto compileNs = medianNs(3, [&] {
            if (build().program.code.size() != instructions)
                throw std::runtime_error("inconsistent program size");
        });
        // Keep every batch intact so all levels see exactly the same input
        // distribution. Bound the number of entries for very short scripts.
        const auto reps = std::clamp<Word>(2'000'000 / cost, 1, 128);
        const auto decisionNs = medianNs(reps, repeat) / samples.size();
        std::cout << '\t' << compileNs / 1000.0 << '\t' << decisionNs;
    }
    std::cout << '\n';
}
} // namespace

int main(int argc, char** argv) {
    const bool checkOnly = argc == 2 && std::string_view(argv[1]) == "--check";
    if (argc != 1 && !checkOnly) {
        std::cerr << "Usage  advcc_bench [--check]\n";
        return 2;
    }
    std::cout << std::fixed << std::setprecision(2) << "script\tlevel\tstatic_vm\tbatch_cost\tcost/decision";
    if (!checkOnly) std::cout << "\tcompile_us\tns/decision";
    std::cout << '\n';
    for (const Workload& work : workloads) {
        const auto samples = examples(work);
        for (unsigned level = 0; level <= 2; ++level) {
            try {
                measure(work, samples, level, checkOnly);
            } catch (const advcc::Error& e) {
                const auto& loc = e.location;
                std::cerr << loc.file << ':' << loc.line << ':' << loc.column << " O" << level << " "
                          << e.what() << '\n';
                return 1;
            } catch (const std::exception& e) {
                std::cerr << work.name << " O" << level << " failed (" << e.what() << ")\n";
                return 1;
            }
        }
    }
}
