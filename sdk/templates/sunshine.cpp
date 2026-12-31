#include <adv/heroes/sunshine.hpp>
#include <adv/team.hpp>

game::ProposalRank choose(game::Hero hero) {
    game::sunshine::Hero me(hero.id());
    unsigned count = game::count(1).value_or(0);
    for (unsigned i = 0; i < count; ++i) {
        unsigned target = game::enemy + i;
        if (me.assassinate().propose(target) == game::SysStatus::Success)
            return game::ProposalRank{2};
        if (me.dagger().propose(target) == game::SysStatus::Success)
            return game::ProposalRank{1};
    }
    return {};
}
