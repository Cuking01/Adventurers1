#pragma once

#include "battle.hpp"

namespace adventure::training {
HeroSpec guard();
HeroSpec mage();
std::optional<Action> choose(const Battle& battle, Side side);
}
