#pragma once

#include "battle.hpp"
#include "vm.hpp"
#include <functional>

namespace adventure {
struct ScriptDecision {
    vm::Result result;
    std::optional<Action> proposal;
};

struct ScriptTeam {
    // Includes global constructors and the optional user initializer.
    std::function<vm::Result(const Battle&, Side)> initialize;
    std::function<ScriptDecision(const Battle&, Side)> decide;
};

struct ScriptForfeit {
    Side loser;
    Tick tick;
    bool initialization;
    vm::Result failure;
};

struct ScriptRecord {
    // One slot per completed step, including steps ending before a decision.
    std::vector<std::optional<Action>> decisions;
    std::optional<ScriptForfeit> forfeit;
    Outcome outcome = Outcome::running;
};

ScriptRecord runScripts(Battle&, const ScriptTeam& red, const ScriptTeam& blue);
void replayScripts(Battle&, const ScriptRecord&);
} // namespace adventure
