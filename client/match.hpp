#pragma once

#include "exchange.hpp"
#include "mixed.hpp"
#include <cmath>

namespace demo {
// Each quarter of the track doubles playback speed. The midpoint is real time.
struct SpeedScale {
    static float at(float position) {
        return std::exp2(4 * std::clamp(position, 0.f, 1.f) - 2);
    }
    static float position(float speed) { return (std::log2(speed) + 2) / 4; }
};

struct Fighter {
    int sprite{};
    bool alive{}, hidden{}, taunt{}, stun{}, marked{}, broken{};
    int chill{}, fortitude{};
    double potential{};
    std::array<float, 3> resources{};
};
using Field = std::array<std::array<Fighter, 3>, 2>;
struct Hit {
    double lost{};
    bool landed{}, critical{}, lethal{};
};
struct Scene {
    adventure::Action action;
    int rank{};
    float time{}, impact{}, duration{};
    Field before{}, paid{}, after{};
    std::array<std::array<Hit, 3>, 2> hits{};
    const Field& visible() const { return time < impact ? paid : after; }
    int targetSlot() const;
    float windup() const;
};

// Advance the simulation only between scenes. The renderer reads value snapshots.
class Match {
    adventure::Battle game_;
    Field field_{};
    std::optional<Scene> scene_;
    std::optional<adventure::Action> lastAction_;
    float wait_ = 0;
    adventure::Tick shownTick_ = 0;
    Field capture() const;
    void step();

public:
    explicit Match(const adventure::mixed::Lineup&, unsigned seed = 1);
    bool paused = false;
    float speed = 1;
    void advance(float dt);
    void skipAction();
    void finish();
    const auto& lastAction() const { return lastAction_; }
    const auto& scene() const { return scene_; }
    const auto& field() const { return scene_ ? scene_->visible() : field_; }
    const auto& game() const { return game_; }
    auto shownTick() const { return shownTick_; }
    bool finished() const { return !scene_ && game_.outcome() != adventure::Outcome::running; }
};
} // namespace demo
