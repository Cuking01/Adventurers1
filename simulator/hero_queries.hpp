#pragma once
#include "battle.hpp"
#include "vm.hpp"
#include <array>
#include <memory>

namespace adventure {
struct ScriptLog {
    Tick tick;
    Side viewer;
    std::vector<vm::Word> payload;
};

// Each team owns a context for one match, including its private random stream.
struct ScriptContext {
    const Battle& battle;
    Side viewer;
    bool deciding = false;
    std::optional<Action> submitted;
    std::array<std::optional<Action>, Formation::capacity> proposals{};
    RandomStream random;
    std::size_t logWords;
    std::vector<ScriptLog> log;
    ScriptContext(const Battle& b, Side side, std::size_t capacity = 0)
        : battle(b), viewer(side), random(b.scriptRandom(side)), logWords(capacity) {}
};

std::shared_ptr<const vm::CallTable> battleCalls();
}
