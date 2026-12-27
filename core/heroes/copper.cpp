#include "copper.hpp"

namespace adventure::heroes {

void Copper::initialize() {
    auto& b = battle();
    beforeDamage.add([this](Damage& d) {
        if (auto* buff = effects.find(Kind::fortitude, id))
            d.modifier.decrease += params_.reduction * buff->stacks;
    }, priority::modify);

    damaged.add([this, &b](const DamageResult& hit) {
        if (hit.damage.origin != Origin::direct || !b.alive(id)) return;
        int stacks = 1;
        if (auto* buff = effects.find(Kind::fortitude, id)) {
            stacks = buff->stacks = std::min(5, buff->stacks + 1);
            buff->expires = b.tick() + params_.keep;
        } else {
            effects.add({Kind::fortitude, id, b.tick() + params_.keep, fortitude,
                         Sign::positive, Strength::strong});
        }
        if (b.recording()) b.log(Style::info, b.label(id) + " 坚韧 " + std::to_string(stacks) + " 层");
    });
}

void Copper::chargeSlash(UnitId target) {
    auto& b = battle();
    auto damage = makeDamage(target, charge, params_.flat + params_.ratio * stat(Stat::attack));
    damage.addition.add([&](const DamageResult& hit) {
        if (hit.lethal) return;
        auto& debuffs = b.hero(target).effects;
        const Tick until = b.tick() + params_.breakTime;
        if (auto* old = debuffs.find(Kind::armorBreak, id)) old->expires = until;
        else debuffs.add({Kind::armorBreak, id, until, charge, Sign::negative, Strength::medium,
                          1, 0, {{Stat::armor, {.decrease = params_.armorBreak}}}});
        if (b.recording()) b.log(Style::info, b.label(target) + " 被破甲，物抗降至 " +
                                  displayNumber(b.hero(target).stat(Stat::armor)));
    });
    damage.act();
}

void Copper::protect() {
    auto& b = battle();
    effects.add({Kind::taunt, id, b.tick() + params_.tauntTime, taunt});
    if (b.recording()) b.log(Style::info, b.label(id) + " 获得嘲讽 " +
                             std::to_string(params_.tauntTime * 25) + " ms");
}

void Copper::unleash(Tile start) {
    auto& b = battle();
    auto* buff = effects.find(Kind::fortitude, id);
    const int stacks = buff ? buff->stacks : 0;
    const double damage = (params_.galeBase + stacks * params_.perStack) * stat(Stat::attack);
    if (buff) effects.remove(buff->id);
    if (b.recording()) b.log(Style::info, b.label(id) + " 消耗 " + std::to_string(stacks) + " 层坚韧");
    for (auto target : b.area(start, 3))
        makeDamage(target, gale, damage, DamageType::physical, Origin::direct, true).act();
}

void Copper::cast(const Action& a) {
    auto& b = battle();
    switch (a.skill) {
    case sword: return params_.attack.strike(b, a);
    case charge: return chargeSlash(std::get<UnitId>(a.aim));
    case taunt: return protect();
    case gale: return unleash(std::get<Tile>(a.aim));
    default: throw std::logic_error("unknown Copper skill");
    }
}

HeroSpec copper(const Tuning& t, const SkillPoints& p) {
    const int passive = p.rank(0), cut = p.rank(2), guard = p.rank(3), wind = p.rank(4);
    Copper::Parameters params{
        {t, p.rank(1)}, t.value("fortitude.reduction", passive), t.ticks("fortitude.duration", passive),
        t.value("charge.flat", cut), t.value("charge.atk", cut), t.value("charge.break", cut),
        t.ticks("charge.duration", cut), t.ticks("taunt.duration", guard),
        t.value("gale.atk", wind), t.value("gale.stack", wind)
    };
    return {{copperId, "王者铜", 2200, {260, 110, 55, 70, 22, 0},
             {basic(sword, t, p.rank(1)),
              {charge, "冲锋斩", false, Target::enemy, t.value("charge.ap", cut), 0,
               t.value("charge.cd", cut), cut},
              {taunt, "陷阵", false, Target::none, t.value("taunt.ap", guard), 0,
               t.value("taunt.cd", guard), guard},
              {gale, "战气罡风", false, Target::tile, t.value("gale.ap", wind), 0,
               t.value("gale.cd", wind), wind, t.value("gale.initial", wind)}},
             100, 50, 200, 100, passive},
            [params](HeroContext ctx) {
                return makeHero<Copper>(ctx, params);
            }};
}
} // namespace adventure::heroes
