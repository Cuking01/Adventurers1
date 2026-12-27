#include "mixed.hpp"
#include "legacy.hpp"
#include "heroes/sunshine_ice.hpp"

namespace adventure::mixed {
using namespace heroes;

Lineup::Lineup(const Tuning& tuning) {
    red = {copper(tuning, legacy::build("00012")), ice(tuning, legacy::build("00012")),
           sunshine(tuning, legacy::build("10002"))};
    blue = {ice(tuning, legacy::build("00111")), copper(tuning, legacy::build("00210")),
            sunshine(tuning, legacy::build("00201"))};
}

// Compare legal actions, keeping formation order for ties. Check target rules per
// skill: a hidden assassin can bypass a guard that would stop a normal attack.
std::optional<Action> choose(const Battle& b, Side side) {
    std::optional<Action> best;
    int priority = 0;
    auto offer = [&](const Action& action, int score) {
        if (score > priority && b.rejection(side, action).empty()) {
            priority = score;
            best = action;
        }
    };
    const auto enemy = opposite(side);
    for (const auto& h : b.team(side).units()) {
        if (!b.alive(h.id)) continue;
        auto single = [&](SkillId skill, int score, std::optional<UnitId> prey = {}) {
            if (score <= priority) return;
            std::optional<UnitId> target;
            for (const auto& v : b.team(enemy).units()) {
                if (!b.rejection(side, {h.id, skill, v.id}).empty()) continue;
                if (prey == v.id) { target = v.id; break; }
                if (!target || v.hp < b.hero(*target).hp) target = v.id;
            }
            if (target) offer({h.id, skill, *target}, score);
        };
        auto self = [&](SkillId skill, int score) { offer({h.id, skill, std::monostate{}}, score); };
        // Three contiguous positions, including fallen units.
        auto area = [&](SkillId skill, int score) { offer({h.id, skill, Tile{enemy, 0}}, score); };
        switch (h.spec.type) {
        case copperId:
            self(taunt, 92);
            if (h.spec.skills[h.skillIndex(gale)].rank == 2 && h.effects.has(Kind::fortitude))
                area(gale, 84);
            single(charge, 60);
            if (h.remainingCooldown(charge) > 0) {
                if (h.effects.has(Kind::fortitude)) area(gale, 58);
                single(sword, 25);
            }
            break;
        case iceId:
            self(ultimate, 96);
            if (h.remainingCooldown(ultimate) == 0 && h.mp >= h.cost({h.id, ultimate, std::monostate{}}).mp)
                break;
            if (b.area({enemy, 0}, 3).size() > 1) area(rain, 72);
            single(bolt, 66);
            single(staff, 22);
            break;
        case sunshineId: {
            const auto& hunter = static_cast<const SunshineIce&>(h);
            const auto* hidden = h.effects.find(Kind::stealth, h.id);
            if (!hidden) self(conceal, 94);
            if (!hunter.prey()) single(hunt, 90);
            if (hidden && hidden->expires - b.tick() > 8 && hunter.potential() < hunter.spendLimit()) break;
            single(assassinate, hidden ? 100 : 68, hunter.prey());
            single(dagger, hidden ? 99 : 30, hunter.prey());
            break;
        }
        }
    }
    return best;
}
} // namespace adventure::mixed
