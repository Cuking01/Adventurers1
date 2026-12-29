#include "advcc/runtime.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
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
    std::function<Word(Word, Word)> reference;
};

// Minimize HP after placing marked, available targets in the first tier.
// The two target-selection scripts instead maximize a score.
Word preferredTarget(Word hp, Word flags) {
    std::pair<Word, Word> best{512, 5};
    for (Word slot = 0; slot < 5; ++slot, hp >>= 8, flags >>= 1) {
        if (hp % 256 == 0 || (flags & 1)) continue;
        const Word tier = flags & 256 ? 0 : 256;
        best = std::min(best, std::pair{tier + hp % 256, slot});
    }
    return best.second;
}

// The host computes expected values independently, outside the timed loop.
// Script U and host Word are both unsigned 64-bit integers.
const Workload workloads[]{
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
    {"fixed_virtual", R"cpp(
        struct Tag { U id = 1; };
        struct Rating {
            U weight = 0;
            virtual U apply(U value) const = 0;
        };
        struct Boost : Tag, Rating {
            U apply(U value) const override { return value + weight; }
        };
        U decide(U x, U y) {
            Boost boosted;
            boosted.weight = x;
            const Rating& policy = boosted;
            for (U slot = 0; slot < 5; ++slot) y = policy.apply(y);
            return y;
        }
    )cpp",
     [](Word x, Word y) { return y + 5 * x; }},
    {"adjusted_member", R"cpp(
        struct Weight { U factor = 2; U bonus = 3; };
        struct Stats {
            U hp = 0;
            U read(U x) const { return hp + x; }
        };
        struct Unit : Weight, Stats {
            U score(U base) const { return factor * base + bonus * hp; }
        };
        using Read = U(Unit::*)(U) const;
        using Score = U(Stats::*)(U) const;
        U decide(U x, U y) {
            Unit u;
            u.hp = x;
            Read read = &Stats::read;
            Score score = static_cast<Score>(&Unit::score);
            return (u.*read)(y) + (u.*score)(y);
        }
    )cpp",
     [](Word x, Word y) { return 4 * x + 3 * y; }},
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
    {"guards", R"cpp(
        U restore(U hp, U mp, U flags) {
            if (hp == 0 || hp > 160 || mp < 30 || (flags & 1)) return 0;
            if (mp >= 80 && hp <= 80) return 2;
            return 1;
        }
        U decide(U x, U y) {
            U hp = x & 255, mp = y & 127, flags = y >> 7;
            if (hp == 0 || (flags & 1)) return 0;
            if (hp <= 48 && mp >= 80) return restore(hp, mp, flags);
            if (flags & 2) return 3;
            if (hp <= 144 && mp >= 40) return restore(hp, mp, flags);
            return 0;
        }
    )cpp",
     [](Word x, Word y) -> Word {
         const Word hp = x % 256, mp = y % 128;
         if (!hp || (y & 128)) return 0;
         if ((y & 256) && !(hp <= 48 && mp >= 80)) return 3;
         if (hp > 144 || mp < 40) return 0;
         return hp <= 80 && mp >= 80 ? 2 : 1;
     }},
    {"cooldown", R"cpp(
        U tick = 0;
        U ready = 0;
        U decide(U x, U y) {
            U now = tick;
            tick = (tick + 1) & 15;
            if (now == 0) ready = 0;
            if (now < ready) return 0;
            U hp = x & 255, mp = y & 127;
            if (hp == 0 || hp > 144 || mp < 40) return 0;
            if (hp <= 80 && mp >= 80) {
                ready = now + 4;
                return 2;
            }
            ready = now + 2;
            return 1;
        }
    )cpp",
     [turn = 0, skip = 0](Word x, Word y) mutable -> Word {
         // Each 16-turn encounter starts with the shared cooldown cleared.
         if (turn++ % 16 == 0) skip = 0;
         if (skip > 0) {
             --skip;
             return 0;
         }
         const Word hp = x % 256, mp = y % 128;
         if (!hp || hp > 144 || mp < 40) return 0;
         const bool strong = mp >= 80 && hp <= 80;
         skip = strong ? 3 : 1;
         return strong ? 2 : 1;
     }},
    {"target", R"cpp(
        U decide(U x, U y) {
            U best = 0, target = 5;
            for (U i = 0; i < 5; ++i) {
                U hp = (x >> (i * 8)) & 255;
                U flags = y >> i;
                U score = 0;
                if (hp && !(flags & 1)) score = 256 - hp + (flags & 256);
                if (score > best) {
                    best = score;
                    target = i;
                }
            }
            return target;
        }
    )cpp",
     preferredTarget},
    {"closure", R"cpp(
        template<class Score>
        U bestOfFive(Score score) {
            U best = 0, target = 5;
            for (U i = 0; i < 5; ++i) {
                U value = score(i);
                if (value > best) {
                    best = value;
                    target = i;
                }
            }
            return target;
        }
        U decide(U x, U y) {
            return bestOfFive([x, y](U i) -> U {
                U hp = (x >> (i * 8)) & 255;
                U flags = y >> i;
                if (!hp || (flags & 1)) return 0;
                return 256 - hp + (flags & 256);
            });
        }
    )cpp",
     preferredTarget},
    {"sort5", R"cpp(
        U decide(U x, U y) {
            U keys[5];
            U live = 0;
            for (U i = 0; i < 5; ++i) {
                U hp = (x >> (i * 8)) & 255;
                if (!hp) continue;
                U armor = (y >> (i * 8)) & 255;
                U key = hp * (256 + armor) * 8 + i;
                U j = live++;
                while (j && keys[j - 1] > key) {
                    keys[j] = keys[j - 1];
                    --j;
                }
                keys[j] = key;
            }
            U order = 0;
            for (U i = 0; i < live && i < 3; ++i)
                order = order * 8 + (keys[i] & 7) + 1;
            return order;
        }
    )cpp",
     [](Word hp, Word armor) {
         constexpr Word excluded = ~Word(0);
         std::array<Word, 5> costs;
         for (Word& cost : costs) {
             cost = hp % 256 ? (hp % 256) * (256 + armor % 256) : excluded;
             hp >>= 8;
             armor >>= 8;
         }
         Word answer = 0;
         for (int i = 0; i < 3; ++i) {
             auto first = std::min_element(costs.begin(), costs.end());
             if (*first == excluded) break;
             answer = (answer << 3) | Word(first - costs.begin() + 1);
             *first = excluded;
         }
         return answer;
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
    auto reference = work.reference; // fresh state for each batch of expected values
    auto add = [&](Word x, Word y) { samples[pos++] = {{x, y}, reference(x, y)}; };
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

struct Settings {
    bool checkOnly = false;
    std::filesystem::path save, load;
};

void measure(const Workload& work, const Batch& samples, unsigned level, const Settings& settings) {
    const advcc::Source source{std::string(work.name) + ".cpp",
                               std::string("using U = unsigned long long;\n") + work.script};
    advcc::CompileOptions options;
    options.optimization = level;
    const auto filename = std::string(work.name) + "-O" + std::to_string(level) + ".advm";
    auto build = [&] {
        if (settings.load.empty()) return advcc::buildImage(advcc::compile(source, options), level != 0);
        std::ifstream stream(settings.load / filename, std::ios::binary);
        if (!stream) throw std::runtime_error("cannot load " + filename);
        return advcc::readImage(stream);
    };
    auto image = build();
    using advcc::ir::Type;
    if (image.result != Type::u64 || image.arguments.size() != 2 || image.arguments[0] != Type::u64 ||
        image.arguments[1] != Type::u64)
        throw std::runtime_error("expected U decide(U, U)");
    const auto instructions = image.program.code.size();
    const vm::Options limits{};
    advcc::Instance instance(settings.save.empty() ? std::move(image) : advcc::Image(image), limits);
    if (!instance.initialize()) throw std::runtime_error("initializer failed");

    auto run = [&] {
        Word cost = 0, peak = 0;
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
            const Word steps = limits.budget - result.remaining;
            cost += steps;
            peak = std::max(peak, steps);
        }
        return std::pair{cost, peak};
    };
    const auto [cost, peak] = run(); // warm the VM and verify every result
    if (!cost) throw std::runtime_error("zero budget consumption");
    auto repeat = [&] {
        if (run() != std::pair{cost, peak}) throw std::runtime_error("inconsistent budget consumption");
    };
    repeat();
    if (!settings.save.empty()) {
        // Write only after checking every reference value. Keep the
        // serialization and file I/O outside both timing loops.
        std::ofstream stream(settings.save / filename, std::ios::binary);
        if (!stream) throw std::runtime_error("cannot open " + filename);
        advcc::writeImage(stream, image);
        stream.close();
        if (!stream) throw std::runtime_error("cannot save " + filename);
    }
    std::cout << work.name << "\tO" << level << '\t' << instructions << '\t' << cost << '\t'
              << double(cost) / samples.size() << '\t' << peak;
    if (!settings.checkOnly) {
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
    Settings settings;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--check") {
            settings.checkOnly = true;
        } else if ((arg == "--save-images" || arg == "--load-images") && i + 1 < argc &&
                   *argv[i + 1] && settings.save.empty() && settings.load.empty()) {
            (arg == "--save-images" ? settings.save : settings.load) = argv[++i];
        } else {
            std::cerr << "Usage  advcc_bench [--check] [--save-images DIR | --load-images DIR]\n";
            return 2;
        }
    }
    if (!settings.save.empty()) {
        std::error_code error;
        std::filesystem::create_directories(settings.save, error);
        if (error) {
            std::cerr << settings.save << "  " << error.message() << '\n';
            return 1;
        }
    }
    std::cout << std::fixed << std::setprecision(2)
              << "script\tlevel\tstatic_vm\tbatch_cost\tcost/decision\tmax_cost";
    if (!settings.checkOnly)
        std::cout << (settings.load.empty() ? "\tcompile_us" : "\tload_us") << "\tns/decision";
    std::cout << '\n';
    for (const Workload& work : workloads) {
        const auto samples = examples(work);
        for (unsigned level = 0; level <= 2; ++level) {
            try {
                measure(work, samples, level, settings);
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
