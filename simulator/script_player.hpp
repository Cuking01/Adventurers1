#pragma once
#include "advcc/runtime.hpp"
#include "hero_queries.hpp"
#include "script_match.hpp"
#include <utility>

namespace adventure {
// Both callbacks borrow the player. Keep it alive until runScripts returns.
class ScriptPlayer {
    ScriptContext context_;
    advcc::Instance instance_;

    void verify(const Battle& b, Side side) const {
        if (&b != &context_.battle || side != context_.viewer)
            throw std::logic_error("script bound to a different team");
    }

public:
    ScriptPlayer(const Battle& b, Side side, advcc::Image image, vm::Options options = {},
                 std::size_t logWords = 0)
        : context_(b, side, logWords), instance_(std::move(image), options, battleCalls(), &context_) {}
    ScriptPlayer(const ScriptPlayer&) = delete;
    ScriptPlayer& operator=(const ScriptPlayer&) = delete;
    const auto& log() const { return context_.log; }
    ScriptTeam callbacks() {
        return {
            [this](const Battle& b, Side side) {
                verify(b, side);
                return instance_.initialize();
            },
            [this](const Battle& b, Side side) {
                verify(b, side);
                context_.submitted.reset();
                context_.deciding = true;
                auto result = instance_.run();
                context_.deciding = false;
                for (auto& slot : context_.proposals) slot.reset();
                if (!result) context_.submitted.reset();
                return ScriptDecision{std::move(result), std::exchange(context_.submitted, std::nullopt)};
            }
        };
    }
};
}
