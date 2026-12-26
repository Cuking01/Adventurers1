#include "heroes.hpp"

namespace adventure::heroes {
namespace {
struct Frost {
    double slow;
    Tick duration;

    void hit(Battle& b, const Action& a, UnitId target, double damage, int count, Tick stun = 0) const {
        b.deal({a.actor, target, a.skill, damage, DamageType::magic}, [&](const DamageResult& hit) {
            auto& effects = b.hero(target).effects;
            if (auto* old = effects.find(Kind::chill, a.actor)) {
                old->stacks = std::min(10, old->stacks + count);
                old->expires = b.tick() + duration;
                old->skill = a.skill;
            } else {
                effects.add({Kind::chill, a.actor, b.tick() + duration, a.skill, Sign::negative,
                             Strength::medium, count, 0, {{Stat::agility, {.decrease = slow}}}});
            }
            bool stunned = !hit.lethal && stun && effects.add({Kind::stun, a.actor, b.tick() + stun, a.skill});
            if (b.recording()) {
                auto stacks = effects.find(Kind::chill, a.actor)->stacks;
                b.log(Style::info, b.label(target) + " 身上来自" + b.label(a.actor) + "的冰寒 " +
                      std::to_string(stacks) + " 层" + (stunned ? "，眩晕 " + std::to_string(stun * 25) + " ms" : ""));
            }
        });
    }
};

void setup(Battle& b, UnitId self, double refund) {
    b.died.add([&b, self, refund](UnitId target) {
        if (!b.alive(self)) return;
        auto* mark = b.hero(target).effects.find(Kind::chill, self);
        if (!mark) return;
        const double gain = b.restoreMp(self, mark->stacks * refund);
        if (b.recording()) b.log(Style::info, b.label(self) + " 汲取 " + std::to_string(mark->stacks) +
                                 " 层冰寒，恢复 " + displayNumber(gain) + " MP");
    });
}
} // namespace

HeroSpec ice(const Tuning& t, const SkillPoints& p) {
    const Frost frost{t.value("chill.slow", p.rank(0)), t.ticks("chill.duration", p.rank(0))};
    const auto refund = t.value("chill.refund", p.rank(0));
    const int arrow = p.rank(2), storm = p.rank(3), club = p.rank(4);
    Skill single{bolt, "寒冰箭", false, Target::enemy, t.value("bolt.ap", arrow), t.value("bolt.mp", arrow),
                 t.ticks("bolt.cd", arrow), [frost, damage = t.value("bolt.damage", arrow)](Battle& b, const Action& a) {
        frost.hit(b, a, std::get<UnitId>(a.aim), damage, 2);
    }};
    Skill area{rain, "冰雨术", false, Target::tile, t.value("rain.ap", storm), t.value("rain.mp", storm),
               t.ticks("rain.cd", storm), [frost, damage = t.value("rain.damage", storm)](Battle& b, const Action& a) {
        for (auto id : b.area(std::get<Tile>(a.aim), 3)) frost.hit(b, a, id, damage, 1);
    }};
    Skill all{ultimate, "真是冰天下之大棍！", false, Target::none, t.value("ultimate.ap", club),
              t.value("ultimate.mp", club), t.ticks("ultimate.cd", club),
              [frost, damage = t.value("ultimate.damage", club), stun = t.ticks("ultimate.stun", club)]
              (Battle& b, const Action& a) {
        for (auto id : b.area({opposite(a.actor.side), 0}, Formation::capacity))
            frost.hit(b, a, id, damage, 2, stun);
    }, t.ticks("ultimate.initial", club)};
    return {iceId, "冰棍", 1500, {80, 30, 60, 60, 12, 21},
            {basic(staff, t, p.rank(1)), single, area, all},
            [refund](Battle& b, UnitId id) { setup(b, id, refund); }, 1000, 40, 150, 2000};
}
} // namespace adventure::heroes
