#include "training.hpp"
#include "vm.hpp"
#include <stdexcept>
#include <string>

using namespace adventure;
using namespace adventure::vm;
using enum Op;
#define CHECK(expr)                                                                                        \
    do {                                                                                                   \
        if (!(expr))                                                                                       \
            throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr);        \
    } while (false)

namespace {
// Only this test knows how to translate between a Battle and this small ABI.
// First legal attack traps after writing its proposal. Later ones succeed.
Program strategy() {
    const auto proposal = local(0), legal = local(1), attempts = absolute(1);
    return {{{MOV, proposal, imm(0)},
             Instruction::branch(JZ, legal, 6),
             {MOV, proposal, imm(1)},
             {ADD, attempts, attempts, imm(1)},
             {EQ, local(2), attempts, imm(1)},
             Instruction::branch(JNZ, local(2), 7),
             RET,
             {TRAP, attempts}},
            {{0, 3}},
            {0}};
}

struct Snapshot {
    Tick tick;
    Outcome outcome;
    std::array<double, 6> resources;
    bool operator==(const Snapshot&) const = default;
};

Snapshot capture(const Battle& b) {
    const auto& r = b.hero({Side::red, 0});
    const auto& v = b.hero({Side::blue, 0});
    return {b.tick(), b.outcome(), {r.hp, r.mp, r.ap, v.hp, v.mp, v.ap}};
}

void replay(unsigned seed) {
    const std::vector<HeroSpec> team{training::guard()};
    std::vector<std::optional<Action>> decisions;
    std::vector<Snapshot> history;
    int failed = 0, attacks = 0;
    {
        Machine red(strategy()), blue(strategy());
        Battle live(team, team, {.seed = seed});
        while (live.outcome() == Outcome::running) {
            auto& decision = decisions.emplace_back();
            live.step([&](const Battle& b, Side side) {
                Machine& vm = side == Side::red ? red : blue;
                const Action action{{side, 0}, 0x1102, UnitId{opposite(side), 0}};
                vm.entryFrame()[1] = b.rejection(side, action).empty();
                const auto result = vm.execute();
                if (!result) {
                    CHECK(result.fault == Fault::trap && result.trapCode == 1 && vm.entryFrame()[0] == 1);
                    ++failed;
                } else if (vm.entryFrame()[0]) {
                    decision = action;
                    ++attacks;
                }
                return decision;
            });
            history.push_back(capture(live));
        }
    }
    CHECK(failed == 2 && attacks > 0);
    Battle playback(team, team, {.seed = seed, .record = false});
    for (std::size_t i = 0; i < decisions.size(); ++i) {
        CHECK(playback.outcome() == Outcome::running);
        playback.step([&](const Battle&, Side) { return decisions[i]; });
        CHECK(capture(playback) == history[i]);
    }
    CHECK(playback.outcome() != Outcome::running && playback.report().empty());
}
} // namespace
int main() {
    for (unsigned seed : {1u, 2u, 42u, 999u})
        replay(seed);
}
