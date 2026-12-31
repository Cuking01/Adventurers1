#include "policies.hpp"
#include <adv/heroes/ice.hpp>

namespace tactics {
game::ProposalRank mage(game::Hero hero) {
    game::ice::Hero me(hero.id());
    const auto r = me.resources().value();
    const auto club = me.ultimate();
    if (club.remaining().value() == 0 && r.mp >= club.cost().value().mp) {
        // Hold AP for the stun if the spell is ready but not yet affordable.
        if (club.propose() != game::SysStatus::Success) return {};
        return game::ProposalRank{5, r.mp / r.maxMp};
    }

    const auto rain = me.iceRain();
    bool spread = false;
    if (areaHits() >= 2 && rain.remaining().value() == 0) {
        const auto cost = rain.cost(areaStart()).value();
        spread = r.mp >= cost.mp;
        if (spread && r.ap < cost.ap) return {};
    }
    // Propose a fallback first. Refresh the same slot if rain is legal.
    unsigned rank = 0;
    if (me.frostBolt().remaining().value() == 0 && strike(me.frostBolt()))
        rank = 2;
    else if (r.ap >= me.staff().baseCost().value().ap && strike(me.staff()))
        rank = 1;
    if (spread && rain.propose(areaStart()) == game::SysStatus::Success) rank = 3;
    return game::ProposalRank{rank, r.ap / r.maxAp};
}
}
