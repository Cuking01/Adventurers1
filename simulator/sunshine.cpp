#include "sunshine.hpp"
#include "heroes/sunshine_ice.hpp"

namespace adventure::simulation {
using namespace heroes;

std::optional<Action> chooseSunshine(const Battle& b, Side side) {
    for (const auto& unit : b.team(side).units()) {
        if (!b.alive(unit.id)) continue;
        const auto& h = dynamic_cast<const SunshineIce&>(unit);
        const auto best = [&](SkillId skill) -> std::optional<Action> {
            std::optional<UnitId> weakest;
            for (const auto& enemy : b.team(opposite(side)).units()) {
                Action action{h.id, skill, enemy.id};
                if (!b.rejection(side, action).empty()) continue;
                if (h.prey() == enemy.id) return action;
                if (!weakest || enemy.hp < b.hero(*weakest).hp) weakest = enemy.id;
            }
            if (weakest) return Action{h.id, skill, *weakest};
            return {};
        };
        const auto* hidden = h.effects.find(Kind::stealth, h.id);
        if (!hidden) {
            Action hide{h.id, conceal, std::monostate{}};
            if (b.rejection(side, hide).empty()) return hide;
        }
        if (auto mark = best(hunt)) return mark;
        // Leave a small margin for other teammates to act before stealth expires.
        if (hidden && hidden->expires - b.tick() > 10 && h.potential() < h.spendLimit()) continue;
        if (auto strike = best(assassinate)) return strike;
        if (auto attack = best(dagger)) return attack;
    }
    return {};
}
} // namespace adventure::simulation
