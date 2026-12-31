#pragma once
#include <adv/battle.hpp>
#include <adv/hero.hpp>
#include <cmath>

namespace game {
// Only ranking metadata crosses the policy boundary. An empty host slot waits.
struct ProposalRank {
    unsigned priority;
    double score = 0;
};

using Proposal = ProposalRank; // Compatibility with earlier scripts.

using Strategy = ProposalRank (*)(Hero);
struct Policy {
    Strategy choose;
    unsigned order; // smaller wins
};
struct Team {
    Policy slots[5];

    unsigned select() const {
        unsigned winner = none;
        ProposalRank best{};
        unsigned order = 0;
        unsigned n = count(0).value();
        for (unsigned slot = 0; slot < n; ++slot) {
            const Policy& policy = slots[slot];
            Hero me(slot);
            if (!policy.choose || !me.alive().value()) continue;
            auto p = policy.choose(me);
            if (!me.hasProposal()) continue;
            if (!std::isfinite(p.score)) p.score = 0;
            if (winner == none || p.priority > best.priority ||
                (p.priority == best.priority && (policy.order < order ||
                 (policy.order == order && p.score > best.score)))) {
                winner = slot;
                best = p;
                order = policy.order;
            }
        }
        return winner;
    }
};
}
