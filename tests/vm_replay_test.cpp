#include "script_match.hpp"
#include "training.hpp"
#include <stdexcept>
#include <string>

using namespace adventure;
using namespace adventure::vm;
using enum Op;
#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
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

const std::vector<HeroSpec> team{training::guard()};

void replay(unsigned seed, bool trap) {
    Program program{{{MOV, local(0), local(1)},
                     Instruction::branch(JZ, local(0), 3),
                     trap ? Instruction{TRAP, local(0)} : Instruction{RET},
                     RET},
                    {{0, 2}}};
    Machine red(program), blue(program);
    Battle live(team, team, {.seed = seed});
    std::vector<Snapshot> history;
    unsigned attacks = 0;
    ScriptTeam script{[](const Battle&, Side) { return Result{}; },
                      [&](const Battle& b, Side side) {
                          history.push_back(capture(b));
                          Machine& vm = side == Side::red ? red : blue;
                          const Action action{{side, 0}, 0x1102, UnitId{opposite(side), 0}};
                          vm.entryFrame()[1] = b.rejection(side, action).empty();
                          ScriptDecision decision{vm.execute(), {}};
                          if (vm.entryFrame()[0]) {
                              decision.proposal = action;
                              ++attacks;
                          }
                          return decision;
                      }};
    auto record = runScripts(live, script, script);
    CHECK(attacks > 0 && record.forfeit.has_value() == trap);
    if (trap) {
        const auto& loss = *record.forfeit;
        CHECK(!loss.initialization && loss.failure.fault == Fault::trap && loss.failure.trapCode == 1);
        CHECK(loss.tick == record.decisions.size() && loss.tick == live.tick());
        CHECK(loss.loser == live.active() && attacks == 1);
        CHECK(capture(live).resources == history.back().resources);
        CHECK(live.outcome() == (loss.loser == Side::red ? Outcome::blue : Outcome::red));
    } else {
        Battle audit(team, team, {.seed = seed});
        std::size_t i = 0;
        for (auto& decision : record.decisions)
            audit.step([&](const Battle& state, Side) {
                CHECK(capture(state) == history.at(i++));
                return decision;
            });
        CHECK(i == history.size());
    }
    Battle playback(team, team, {.seed = seed, .record = false});
    replayScripts(playback, record);
    CHECK(capture(playback) == capture(live) && playback.report().empty());
}

void initialization(Side first, bool failFirst) {
    Program broken{{{TRAP, imm(42)}}, {{0, 0}}};
    Machine red(broken), blue(broken);
    std::vector<Side> order;
    ScriptTeam script{[&](const Battle&, Side side) {
                          order.push_back(side);
                          if (!failFirst && side == first) return Result{};
                          return (side == Side::red ? red : blue).execute();
                      },
                      {}};
    Battle battle(team, team, {.first = first});
    const auto record = runScripts(battle, script, script);
    CHECK(order.front() == first && order.size() == (failFirst ? 1u : 2u));
    CHECK(record.decisions.empty() && record.forfeit && record.forfeit->initialization);
    CHECK(record.forfeit->failure.trapCode == 42 && record.forfeit->tick == 0);
    const auto loser = failFirst ? first : opposite(first);
    CHECK(record.forfeit->loser == loser);
    CHECK(record.outcome == (loser == Side::red ? Outcome::blue : Outcome::red));
    CHECK(!(loser == Side::red ? blue : red).failure());
    Battle playback(team, team, {.first = first});
    replayScripts(playback, record);
    CHECK(capture(playback) == capture(battle));
}
} // namespace
int main() {
    for (bool fail : {false, true}) {
        for (unsigned seed : {1u, 2u, 42u, 999u})
            replay(seed, fail);
        for (Side side : {Side::red, Side::blue})
            initialization(side, fail);
    }
    Battle battle(team, team);
    ScriptTeam hostFailure{[](const Battle&, Side) { return Result{Fault::host, 0, 0}; }, {}};
    try {
        runScripts(battle, hostFailure, hostFailure);
    } catch (const std::runtime_error&) {
        CHECK(battle.outcome() == Outcome::running);
        return 0;
    }
    return 1;
}
