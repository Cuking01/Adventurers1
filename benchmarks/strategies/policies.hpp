#pragma once
#include <adv/team.hpp>

namespace tactics {
void scout();
unsigned areaStart();
unsigned areaHits();
bool strike(game::Skill skill, unsigned preferred = game::none);

game::ProposalRank guard(game::Hero hero);
game::ProposalRank mage(game::Hero hero);
game::ProposalRank hunter(game::Hero hero);
}
