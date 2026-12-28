#include "line.hpp"

// Prefer the leftmost maximum. A gap consumes range just like a live target.
Aim choose(std::span<const Enemy> line, unsigned width, unsigned power) {
    Aim best({}, 0);
    if (width > line.size()) width = line.size();
    for (unsigned i = 0; i + width <= line.size(); ++i) {
        auto area = line.subspan(i, width);
        unsigned damage = 0;
        for (auto enemy : area)
            damage += enemy.hp < power ? enemy.hp : power;
        if (damage > best.damage) best = Aim(area, damage);
    }
    return best;
}
