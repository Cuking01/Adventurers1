#include "hero_queries.hpp"
#include "training.hpp"
#include <adv/protocol.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace {
using namespace adventure;
using namespace adventure::vm;
using enum Op;
namespace sys = game::sys;
using Clock = std::chrono::steady_clock;
using Data = std::vector<Word>;
constexpr Index budget = 4'000'000;
constexpr Index batch = 64;
constexpr Word enemy = Word{1} << 32;
constexpr Word sword = (0x11 << 3) | 1;

// Program construction, validation and initial argument packing stay outside
// the timer. Use exactly the same input restores for the no-SYS control.
Program program(Index op, const Data& data, Index count, bool control) {
    Program p{{}, {{0, 1}}, data};
    for (Index i = 0; i < count; ++i) {
        if (op != sys::debug) {
            // Only the first three cells can hold inputs to these calls.
            for (Index j = 0; j < 3 && j < data.size(); ++j)
                p.code.emplace_back(MOV, absolute(globalBase + j), imm(data[j]));
        }
        if (!control)
            p.code.push_back(Instruction::sys(local(0), imm(op), imm(globalBase), imm(data.size())));
    }
    p.code.emplace_back(RET);
    return p;
}

double sample(Machine& machine, ScriptContext& ctx, Index count, Index reps, bool logging, Word status) {
    if (logging) ctx.log.reserve(count);
    const auto start = Clock::now();
    for (Index i = 0; i < reps; ++i) {
        ctx.submitted.reset();
        ctx.logWords = logging ? budget : 0;
        if (!machine.execute() || machine.entryFrame()[0] != status)
            throw std::runtime_error("unexpected result in SYS benchmark");
        if (logging) {
            if (ctx.log.size() != count) throw std::runtime_error("missing log entry");
            ctx.log.clear();
        }
    }
    return std::chrono::duration<double, std::nano>(Clock::now() - start).count() / (count * reps);
}

double median(std::array<double, 7> values) {
    std::ranges::sort(values);
    return values[values.size() / 2];
}

double addCost(ScriptContext& ctx) {
    Program p{{}, {{0, 2}}, {}};
    for (Index i = 0; i < 1024; ++i)
        p.code.emplace_back(ADD, local(1), local(1), imm(1));
    p.code.emplace_back(RET);
    Machine add(std::move(p));
    std::array<double, 7> timings;
    for (auto& ns : timings) ns = sample(add, ctx, 1024, 512, false, 0);
    return median(timings);
}

void measure(ScriptContext& ctx, double add, const std::string& label,
             Index op, Data data, bool logging = false, game::SysStatus status = {}) {
    const auto count = op == sys::submit ? 1u : batch;
    const auto reps = std::max(16u, 16384 / (count * (1 + Index(data.size()) / 64)));
    Machine run(program(op, data, count, false), {.budget = budget}, battleCalls(), &ctx);
    Machine control(program(op, data, count, true), {.budget = budget});
    std::array<double, 7> timings;
    for (auto& ns : timings) {
        const double base = sample(control, ctx, count, reps, false, 0);
        ns = sample(run, ctx, count, reps, logging, Word(status)) - base;
    }
    const auto ns = median(timings);
    std::cout << std::left << std::setw(24) << label << std::right << std::setw(9) << data.size()
              << std::setw(12) << ns << std::setw(12) << ns / add << '\n';
}
}

int main() {
    const std::vector<HeroSpec> lineup(5, training::guard());
    Battle battle(lineup, lineup, {.first = Side::red, .record = false});
    ScriptContext ctx(battle, Side::red);
    ctx.deciding = true;
    const auto add = addCost(ctx);
    std::cout << std::fixed << std::setprecision(2) << "ADD " << add << " ns\n"
              << "call                        cells     ns/call    ADD eq.\n";
    measure(ctx, add, "tick", sys::tick, {0});
    measure(ctx, add, "hp", sys::hp, {enemy});
    measure(ctx, add, "hp/invalid", sys::hp, {15}, false, game::SysStatus::InvalidUnit);
    measure(ctx, add, "resources", sys::resources, Data(6));
    measure(ctx, add, "random", sys::random, {0});
    measure(ctx, add, "roster/5", sys::roster, {1,0,0,0,0,0});
    measure(ctx, add, "roster/too small", sys::roster, {1}, false, game::SysStatus::BufferTooSmall);
    measure(ctx, add, "rank", sys::rank, {0, sword});
    measure(ctx, add, "submit", sys::submit, {0, sword, enemy});
    for (unsigned n : {0, 4, 32, 128}) {
        auto& effects = battle.hero({Side::red, 0}).effects;
        while (effects.all().size() < n)
            effects.add({Kind::trainingMark, {Side::blue, 0}, 100, 0, Sign::negative,
                         Strength::weak, 1, 0, {{Stat::attack, {.decrease = .001}}}});
        const auto suffix = "/" + std::to_string(n);
        measure(ctx, add, "buffs" + suffix, sys::buffs, Data(1 + n));
        measure(ctx, add, "stat" + suffix, sys::stat, {0, 0});
        measure(ctx, add, "stats" + suffix, sys::stats, Data(6));
        measure(ctx, add, "cost" + suffix, sys::cost, {0, sword, enemy});
        measure(ctx, add, "check" + suffix, sys::check, {0, sword, enemy});
    }
    for (unsigned n : {4, 64, 512, 2048}) {
        Data message(3 + n, 'a');
        message[0] = 1;
        message[1] = 0;
        message[2] = n;
        measure(ctx, add, "log/off/" + std::to_string(n), sys::debug, message);
        measure(ctx, add, "log/on/" + std::to_string(n), sys::debug, message, true);
        Data numbers(1 + (n + 31) / 32 + n, ~Word{0});
        numbers[0] = n;
        measure(ctx, add, "log/numbers/" + std::to_string(n), sys::debug, numbers, true);
    }
}
