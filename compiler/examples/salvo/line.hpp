#pragma once
#include <span>

struct Enemy {
    unsigned hp;
};

// The caller owns the slots. A returned view borrows a contiguous subrange.
struct Aim {
    std::span<const Enemy> slots;
    unsigned damage;
    Aim(std::span<const Enemy> area, unsigned dealt) : slots(area), damage(dealt) {}
};
