#pragma once

#include "heroes/heroes.hpp"

namespace adventure::mixed {
struct Lineup {
    std::vector<HeroSpec> red, blue;
    explicit Lineup(const heroes::Tuning&);
};
std::optional<Action> choose(const Battle&, Side);
} // namespace adventure::mixed
