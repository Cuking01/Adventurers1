#include "proposal.hpp"

// One static counter per specialization. The toy cycle stands in for
// readiness information supplied by a host.
template<unsigned Slot>
Proposal propose(unsigned slot) {
    static unsigned calls;
    unsigned phase = (slot + ++calls) % 4;
    if (phase == 0) return Proposal{2, 2};
    if (phase == 1) return Proposal{};
    return Proposal{1, 1};
}

Proposal first(unsigned slot) { return propose<0>(slot); }
Proposal second(unsigned slot) { return propose<1>(slot); }
Proposal third(unsigned slot) { return propose<2>(slot); }
Proposal fourth(unsigned slot) { return propose<3>(slot); }
Proposal fifth(unsigned slot) { return propose<4>(slot); }
