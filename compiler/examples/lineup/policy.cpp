#include "proposal.hpp"

// One copy of this local state per linked hero. The toy cycle stands
// in for readiness information from the game.
Proposal propose(unsigned slot) {
    static unsigned calls;
    unsigned phase = (slot + ++calls) % 4;
    if (phase == 0) return Proposal{2, 2};
    if (phase == 1) return Proposal{};
    return Proposal{1, 1};
}
