#include "policies.hpp"

namespace {
// Equal urgency and score rotate to the slot after the last winner.
// Advance the cursor only if the host actually accepted the decision.
unsigned cursor;
}

void decide() {
    tactics::scout();
    game::Strategy policies[5] = {
        tactics::guard, tactics::mage, tactics::hunter, tactics::guard, tactics::mage
    };
    const unsigned n = game::count(0).value();
    unsigned winner = game::none;
    game::ProposalRank best{};
    for (unsigned i = 0; i < n; ++i) {
        const unsigned slot = (cursor + i) % n;
        game::Hero me(slot);
        if (!me.alive().value()) continue;
        auto rank = policies[slot](me);
        if (!me.hasProposal()) continue;
        if (winner == game::none || rank.priority > best.priority ||
            (rank.priority == best.priority && rank.score > best.score)) {
            winner = slot;
            best = rank;
        }
    }
    if (winner != game::none && game::Hero(winner).commit() == game::SysStatus::Success)
        cursor = winner + 1;
}
