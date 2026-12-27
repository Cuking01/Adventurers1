#include "proposal.hpp"

extern Proposal first(unsigned);
extern Proposal second(unsigned);
extern Proposal third(unsigned);
extern Proposal fourth(unsigned);
extern Proposal fifth(unsigned);

using Policy = Proposal (*)(unsigned);
constexpr Policy plans[] = {first, second, third, fourth, fifth};
constexpr unsigned priority[] = {2, 5, 3, 1, 4};

unsigned decide(unsigned occupied) {
    // Evaluate every occupied slot once, even after an urgent proposal.
    // Ties within a priority keep the earlier slot.
    unsigned best = 0;
    Proposal winner{};
    for (unsigned slot = 0; slot < 5; ++slot) {
        if (!(occupied & (1u << slot))) continue;
        Proposal offer = plans[slot](slot);
        if (!offer.action) continue;
        if (!winner.action || offer.urgency > winner.urgency ||
            (offer.urgency == winner.urgency && priority[slot] > priority[best])) {
            best = slot;
            winner = offer;
        }
    }
    return winner.action ? 10 * (best + 1) + winner.action : 0;
}
