#include "ice.hpp"

namespace adventure::heroes {

void IceStick::initialize() {
    auto& b = battle();
    b.died.add([this, &b](UnitId target) {
        if (!b.alive(id)) return;
        auto* mark = b.hero(target).effects.find(Kind::chill, id);
        if (!mark) return;
        const double gain = restoreMp(mark->stacks * params_.refund);
        if (b.recording()) b.log(Style::info, b.label(id) + " 汲取 " + std::to_string(mark->stacks) +
                                 " 层冰寒，恢复 " + displayNumber(gain) + " MP");
    });
}

void IceStick::hit(SkillId skill, UnitId target, double damage, int count, Tick stun) {
    auto& b = battle();
    auto hit = makeDamage(target, skill, damage, DamageType::magic, Origin::direct, skill != bolt);
    hit.addition.add([&](const DamageResult& result) {
        auto& debuffs = b.hero(target).effects;
        if (auto* old = debuffs.find(Kind::chill, id)) {
            old->stacks = std::min(10, old->stacks + count);
            old->expires = b.tick() + params_.duration;
            old->skill = skill;
        } else {
            debuffs.add({Kind::chill, id, b.tick() + params_.duration, skill, Sign::negative,
                         Strength::medium, count, 0, {{Stat::agility, {.decrease = params_.slow}}}});
        }
        bool stunned = !result.lethal && stun && debuffs.add({Kind::stun, id, b.tick() + stun, skill});
        if (b.recording()) {
            const auto* mark = debuffs.find(Kind::chill, id);
            if (!mark) return;
            const auto stacks = mark->stacks;
            b.log(Style::info, b.label(target) + " 身上来自" + b.label(id) + "的冰寒 " +
                  std::to_string(stacks) + " 层" + (stunned ? "，眩晕 " + std::to_string(stun * 25) + " ms" : ""));
        }
    });
    hit.act();
}

void IceStick::cast(const Action& a) {
    auto& b = battle();
    switch (a.skill) {
    case staff: return params_.attack.strike(b, a);
    case bolt: return hit(bolt, std::get<UnitId>(a.aim), params_.boltDamage, 2);
    case rain:
        for (auto target : b.area(std::get<Tile>(a.aim), 3))
            hit(rain, target, params_.rainDamage, 1);
        return;
    case ultimate:
        for (auto target : b.area({opposite(id.side), 0}, Formation::capacity))
            hit(ultimate, target, params_.ultimateDamage, 2, params_.stun);
        return;
    default: throw std::logic_error("unknown IceStick skill");
    }
}

HeroSpec ice(const Tuning& t, const SkillPoints& p) {
    const int passive = p.rank(0), arrow = p.rank(2), storm = p.rank(3), club = p.rank(4);
    IceStick::Parameters params{
        {t, p.rank(1)}, t.value("chill.slow", passive), t.value("chill.refund", passive),
        t.ticks("chill.duration", passive), t.value("bolt.damage", arrow),
        t.value("rain.damage", storm), t.value("ultimate.damage", club), t.ticks("ultimate.stun", club)
    };
    return {{iceId, "冰棍", 1500, {80, 30, 60, 60, 12, 21},
             {basic(staff, t, p.rank(1)),
              {bolt, "寒冰箭", false, Target::enemy, t.value("bolt.ap", arrow), t.value("bolt.mp", arrow),
               t.value("bolt.cd", arrow), arrow},
              {rain, "冰雨术", false, Target::tile, t.value("rain.ap", storm), t.value("rain.mp", storm),
               t.value("rain.cd", storm), storm},
              {ultimate, "真是冰天下之大棍！", false, Target::none, t.value("ultimate.ap", club),
               t.value("ultimate.mp", club), t.value("ultimate.cd", club), club, t.value("ultimate.initial", club)}},
             1000, 40, 150, 2000, passive},
            [params](HeroContext ctx) {
                return makeHero<IceStick>(ctx, params);
            }};
}
} // namespace adventure::heroes
