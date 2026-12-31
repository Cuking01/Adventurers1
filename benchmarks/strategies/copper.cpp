#include "policies.hpp"
#include <adv/heroes/copper.hpp>

namespace tactics {
game::ProposalRank guard(game::Hero hero) {
    game::copper::Hero me(hero.id());
    const auto r = me.resources().value();
    if (r.hp > r.maxHp * 0.3 && me.taunt().remaining().value() == 0 &&
        me.taunt().propose() == game::SysStatus::Success)
        return game::ProposalRank{4, r.hp / r.maxHp};

    const auto slash = me.charge();
    const bool ready = slash.remaining().value() == 0;
    if (ready && r.ap < slash.baseCost().value().ap) return {};
    if (!ready && r.ap < me.sword().baseCost().value().ap) return {};

    unsigned rank = strike(me.sword()) ? 1 : 0;
    if (ready && strike(slash)) rank = 2;
    if (areaHits() >= 2 && me.gale().remaining().value() == 0 && me.fortitude().value().valid() &&
        me.gale().propose(areaStart()) == game::SysStatus::Success)
        rank = 3;
    return game::ProposalRank{rank, r.ap / r.maxAp};
}
}
