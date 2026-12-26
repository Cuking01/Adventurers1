#pragma once

#include "heroes/heroes.hpp"

namespace adventure::legacy {
SkillPoints build(std::string_view ranks);
std::optional<Action> choose(const Battle&, Side, bool conditionalReserve = false);
}
