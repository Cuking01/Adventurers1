#pragma once

struct Patient {
    int hp;     // 0 is down, 100 is full
    int danger; // expected incoming damage in tens
};

constexpr unsigned partySize = 4;
using Party = Patient[partySize];

// Slots are one-based. Zero means there is no target in that position.
struct Targets {
    unsigned primary;
    unsigned secondary;
};
