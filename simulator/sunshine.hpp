#pragma once

#include "battle.hpp"

namespace adventure::simulation {
std::optional<Action> chooseSunshine(const Battle&, Side);
}
