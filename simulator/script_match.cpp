#include "script_match.hpp"
#include <stdexcept>

namespace adventure {
namespace {
bool strategyFault(vm::Fault fault) {
    return fault != vm::Fault::none && fault != vm::Fault::host && fault != vm::Fault::reentry;
}

void requireStart(const Battle& battle) {
    if (battle.tick() || battle.outcome() != Outcome::running)
        throw std::logic_error("script match requires a fresh battle");
}
} // namespace

ScriptRecord runScripts(Battle& battle, const ScriptTeam& red, const ScriptTeam& blue) {
    requireStart(battle);
    ScriptRecord record;
    auto team = [&](Side side) -> const ScriptTeam& { return side == Side::red ? red : blue; };
    auto lose = [&](Side side, bool init, vm::Result failure) {
        if (!strategyFault(failure.fault)) throw std::runtime_error("script host failure");
        record.forfeit = ScriptForfeit{side, battle.tick(), init, std::move(failure)};
        battle.forfeit(side);
    };
    for (Side side : {battle.active(), opposite(battle.active())}) {
        if (auto result = team(side).initialize(battle, side); !result) {
            lose(side, true, std::move(result));
            break;
        }
    }
    while (battle.outcome() == Outcome::running) {
        std::optional<Action> decision;
        battle.step([&](const Battle& state, Side side) {
            auto [result, proposal] = team(side).decide(state, side);
            if (!result)
                lose(side, false, std::move(result));
            else
                decision = std::move(proposal);
            return decision;
        });
        if (!record.forfeit) record.decisions.push_back(decision);
    }
    record.outcome = battle.outcome();
    return record;
}

void replayScripts(Battle& battle, const ScriptRecord& record) {
    requireStart(battle);
    auto check = [](bool ok) {
        if (!ok) throw std::invalid_argument("script replay diverged");
    };
    for (const auto& decision : record.decisions) {
        check(battle.outcome() == Outcome::running);
        bool requested = false;
        battle.step([&](const Battle&, Side) {
            requested = true;
            return decision;
        });
        check(requested || !decision);
    }
    if (const auto& loss = record.forfeit) {
        check(strategyFault(loss->failure.fault) && battle.outcome() == Outcome::running &&
              battle.tick() == loss->tick);
        if (loss->initialization) {
            check(record.decisions.empty());
            battle.forfeit(loss->loser);
        } else {
            // Reproduce expiration, periodic effects and regen on the failed tick.
            bool requested = false;
            battle.step([&](const Battle&, Side side) {
                check(side == loss->loser);
                requested = true;
                battle.forfeit(side);
                return std::nullopt;
            });
            check(requested);
        }
    }
    check(record.outcome != Outcome::running && battle.outcome() == record.outcome);
}
} // namespace adventure
