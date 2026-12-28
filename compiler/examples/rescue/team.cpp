#include "party.hpp"

#include <iterator>

extern Targets prioritize(const Party& party);
extern unsigned nextMedic(unsigned ready);

struct Observation {
    unsigned ready; // one bit per medic, least significant bit first
    Party party;
};

// A repeating input trace, independent of previous decisions.
constexpr Observation trace[] = {
    {0b111, {{100, 0}, { 0, 0}, {100, 0}, {75, 2}}},
    {0b111, {{100, 2}, { 0, 8}, {100, 0}, { 0, 1}}},
    {0b101, {{ 70, 3}, { 0, 8}, {100, 8}, {40, 0}}},
    {0b000, {{ 30, 1}, {95, 2}, {100, 0}, { 0, 0}}},
    {0b111, {{ 80, 2}, {15, 0}, { 40, 3}, {20, 0}}},
    {0b111, {{ 80, 1}, {60, 2}, { 50, 1}, {20, 1}}},
};

unsigned long long decide() {
    constexpr unsigned frames = std::size(trace);
    static unsigned frame;
    const auto& now = trace[frame];
    frame = (frame + 1) % frames;

    Targets targets = prioritize(now.party);
    if (!targets.primary) return 0;
    unsigned medic = nextMedic(now.ready);
    if (!medic) return 0;
    return medic * 100 + targets.primary * 10 + targets.secondary;
}
