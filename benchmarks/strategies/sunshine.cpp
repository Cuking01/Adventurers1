#include "policies.hpp"
#include <adv/heroes/sunshine.hpp>

namespace tactics {
game::ProposalRank hunter(game::Hero hero) {
    game::sunshine::Hero me(hero.id());
    const bool hidden = me.has(game::Status::Stealth).value();
    if (!hidden && me.conceal().remaining().value() == 0 &&
        me.conceal().propose() == game::SysStatus::Success)
        return game::ProposalRank{4};

    const auto prey = me.prey().value();
    if (prey == game::none && me.hunt().remaining().value() == 0 && strike(me.hunt()))
        return game::ProposalRank{4};
    if (hidden && me.potential().value() < 12.) return {};
    const auto ap = me.ap().value();
    if (me.assassinate().remaining().value() == 0 && strike(me.assassinate(), prey))
        return game::ProposalRank{hidden ? 5u : 3u, ap / me.maxAp().value()};
    if (strike(me.dagger(), prey))
        return game::ProposalRank{hidden ? 4u : 1u, ap / me.maxAp().value()};
    return {};
}
}
