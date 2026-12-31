#include <adv/team.hpp>

game::ProposalRank choose(game::Hero);
unsigned arbitrate(const game::Team&);

void decide() {
    game::Team team{{{choose, 0}}};
    auto id = arbitrate(team);
    if (id != game::none) game::Hero(id).commit();
}
