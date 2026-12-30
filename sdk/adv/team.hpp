#pragma once
#include <adv/battle.hpp>
#include <adv/hero.hpp>

namespace game {
// An empty proposal waits. Equal scores use the player's order, then formation order.
struct Proposal {
    Action action;
    unsigned priority;
    bool present;
};
inline Proposal propose(Action action, unsigned priority) {
    return Proposal{action, priority, true};
}

using Strategy = Proposal (*)(Hero);
struct Policy {
    Strategy choose;
    unsigned order; // smaller wins
};
struct Team {
    Policy slots[5];

    Proposal select() const {
        Proposal winner{};
        unsigned order = 0;
        unsigned n = count(0).value();
        for (unsigned slot = 0; slot < n; ++slot) {
            const Policy& policy = slots[slot];
            Hero me(slot);
            if (!policy.choose || !me.alive().value()) continue;
            auto p = policy.choose(me);
            if (!p.present || p.action.actor != slot || !p.action.canCast().value_or(0)) continue;
            if (!winner.present || p.priority > winner.priority ||
                (p.priority == winner.priority && policy.order < order)) {
                winner = p;
                order = policy.order;
            }
        }
        return winner;
    }
};
}
