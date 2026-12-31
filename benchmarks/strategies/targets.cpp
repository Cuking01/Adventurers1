#include "policies.hpp"

namespace tactics {
namespace {
unsigned slots, start, hits;
double hp[5];
}

// Keep empty and hidden slots in the line. Only a single-target skill
// needs to ask whether a living enemy can actually be picked.
void scout() {
    slots = game::count(1).value();
    for (unsigned i = 0; i < slots; ++i) {
        game::Hero enemy(game::enemy + i);
        hp[i] = enemy.alive().value() ? enemy.hp().value() : 0.;
    }

    start = game::enemy;
    hits = 0;
    double bestTotal = 0;
    for (unsigned i = 0; i < slots; ++i) {
        unsigned live = 0;
        double total = 0;
        for (unsigned j = i; j < i + 3 && j < slots; ++j) {
            if (hp[j] > 0) {
                ++live;
                total += hp[j];
            }
        }
        // Among equally crowded windows, focus the most wounded group.
        if (live > hits || (live == hits && total < bestTotal)) {
            start = game::enemy + i;
            hits = live;
            bestTotal = total;
        }
    }
}

unsigned areaStart() { return start; }
unsigned areaHits() { return hits; }

bool strike(game::Skill skill, unsigned preferred) {
    unsigned best = game::none;
    double low = 0;
    for (unsigned i = 0; i < slots; ++i) {
        const unsigned target = game::enemy + i;
        if (hp[i] <= 0) continue;
        if (target != preferred && best != game::none && hp[i] >= low) continue;
        if (!skill.canTarget(target).value()) continue;
        best = target;
        low = hp[i];
        if (best == preferred) break;
    }
    return best != game::none && skill.propose(best) == game::SysStatus::Success;
}
}
