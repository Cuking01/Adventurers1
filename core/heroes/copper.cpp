#include "heroes.hpp"

namespace adventure::heroes {
namespace {
void setup(Battle& b, UnitId self, double reduction, Tick duration) {
    b.beforeDamage.add([&b, self, reduction](Damage& d) {
        if (d.target != self) return;
        if (auto* buff = b.hero(self).effects.find(Kind::fortitude, self))
            d.modifier.decrease += reduction * buff->stacks;
    }, priority::modify);

    b.damaged.add([&b, self, duration](const DamageResult& hit) {
        if (hit.damage.target != self || hit.damage.origin != Origin::direct || !b.alive(self)) return;
        auto& effects = b.hero(self).effects;
        int stacks = 1;
        if (auto* buff = effects.find(Kind::fortitude, self)) {
            stacks = buff->stacks = std::min(5, buff->stacks + 1);
            buff->expires = b.tick() + duration;
        } else {
            effects.add({Kind::fortitude, self, b.tick() + duration, fortitude,
                         Sign::positive, Strength::strong});
        }
        if (b.recording()) b.log(Style::info, b.label(self) + " 坚韧 " + std::to_string(stacks) + " 层");
    });
}

Skill makeCharge(const Tuning& t, int rank) {
    const auto flat = t.value("charge.flat", rank), ratio = t.value("charge.atk", rank);
    const auto percent = t.value("charge.break", rank);
    const auto duration = t.ticks("charge.duration", rank);
    return {charge, "冲锋斩", false, Target::enemy, t.value("charge.ap", rank), 0,
            t.ticks("charge.cd", rank), [=](Battle& b, const Action& a) {
        const auto target = std::get<UnitId>(a.aim);
        b.deal({a.actor, target, charge, flat + ratio * b.hero(a.actor).stat(Stat::attack)},
               [&](const DamageResult& hit) {
            if (hit.lethal) return;
            auto& effects = b.hero(target).effects;
            if (auto* old = effects.find(Kind::armorBreak, a.actor)) old->expires = b.tick() + duration;
            else effects.add({Kind::armorBreak, a.actor, b.tick() + duration, charge, Sign::negative,
                              Strength::medium, 1, 0, {{Stat::armor, {.decrease = percent}}}});
            if (b.recording()) b.log(Style::info, b.label(target) + " 被破甲，物抗降至 " +
                                      displayNumber(b.hero(target).stat(Stat::armor)));
        });
    }};
}

Skill makeGale(const Tuning& t, int rank) {
    const auto base = t.value("gale.atk", rank), perStack = t.value("gale.stack", rank);
    return {gale, "战气罡风", false, Target::tile, t.value("gale.ap", rank), 0,
            t.ticks("gale.cd", rank), [=](Battle& b, const Action& a) {
        auto& actor = b.hero(a.actor);
        auto* buff = actor.effects.find(Kind::fortitude, a.actor);
        const int stacks = buff ? buff->stacks : 0;
        const double damage = (base + stacks * perStack) * actor.stat(Stat::attack);
        if (buff) actor.effects.remove(buff->id);
        if (b.recording()) b.log(Style::info, b.label(a.actor) + " 消耗 " + std::to_string(stacks) + " 层坚韧");
        for (auto target : b.area(std::get<Tile>(a.aim), 3))
            b.deal({a.actor, target, gale, damage});
    }, t.ticks("gale.initial", rank)};
}
} // namespace

HeroSpec copper(const Tuning& t, const SkillPoints& points) {
    const auto duration = t.ticks("taunt.duration", points.rank(3));
    const auto reduction = t.value("fortitude.reduction", points.rank(0));
    const auto keep = t.ticks("fortitude.duration", points.rank(0));
    Skill protect{taunt, "陷阵", false, Target::none, t.value("taunt.ap", points.rank(3)), 0,
                  t.ticks("taunt.cd", points.rank(3)), [duration](Battle& b, const Action& a) {
        b.hero(a.actor).effects.add({Kind::taunt, a.actor, b.tick() + duration, taunt});
        if (b.recording()) b.log(Style::info, b.label(a.actor) + " 获得嘲讽 " +
                                 std::to_string(duration * 25) + " ms");
    }};
    return {copperId, "王者铜", 2200, {260, 110, 55, 70, 22, 0},
            {basic(sword, t, points.rank(1)), makeCharge(t, points.rank(2)), protect, makeGale(t, points.rank(4))},
            [=](Battle& b, UnitId id) { setup(b, id, reduction, keep); }, 100, 50, 200, 100};
}
} // namespace adventure::heroes
