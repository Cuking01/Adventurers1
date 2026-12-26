#include "training.hpp"

namespace adventure::training {
namespace {
void strike(Battle& b, const Action& a) {
    b.deal({a.actor, std::get<UnitId>(a.aim), a.skill, b.hero(a.actor).stat(Stat::attack),
            DamageType::physical, Origin::direct, .2});
}

void bash(Battle& b, const Action& a) {
    const UnitId target = std::get<UnitId>(a.aim);
    b.deal({a.actor, target, a.skill, 36}, [&](const DamageResult& hit) {
        if (!hit.lethal && b.hero(target).effects.add({Kind::stun, a.actor, b.tick() + 16, a.skill}))
            if (b.recording()) b.log(Style::info, b.label(target) + " 眩晕 0.4 秒");
    });
}

void thorns(Battle& b, UnitId self) {
    b.damaged.add([&b, self](const DamageResult& hit) {
        const auto& d = hit.damage;
        if (d.target != self || d.origin != Origin::direct || !b.alive(d.source)) return;
        if (b.recording()) b.log(Style::info, b.label(self) + " 触发「荆棘」");
        b.deal({self, d.source, 0x1100, hit.lost * .25, DamageType::pure, Origin::indirect});
    });
}

void mark(Battle& b, const Action& a) {
    for (auto target : b.area(std::get<Tile>(a.aim), 3)) {
        auto& effects = b.hero(target).effects;
        auto* existing = effects.find(Kind::trainingMark, a.actor);
        const int stacks = existing ? existing->stacks : 0;
        b.deal({a.actor, target, a.skill, 46. + stacks * 8, DamageType::magic},
               [&](const DamageResult&) {
            const Tick until = b.tick() + 160;
            if (auto* m = effects.find(Kind::trainingMark, a.actor)) {
                m->stacks = std::min(3, m->stacks + 1);
                m->expires = until;
            } else {
                effects.add({Kind::trainingMark, a.actor, until, a.skill, Sign::negative,
                             Strength::medium, 1, 0, {{Stat::agility, {.decrease = .08}}}});
            }
            if (b.recording()) b.log(Style::info, b.label(target) + " 的霜印叠至 " +
                std::to_string(effects.find(Kind::trainingMark, a.actor)->stacks) + " 层");
        });
    }
}

void harvest(Battle& b, UnitId self) {
    b.died.add([&b, self](UnitId victim) {
        if (!b.alive(self)) return;
        if (auto* m = b.hero(victim).effects.find(Kind::trainingMark, self)) {
            const auto gain = b.restoreMp(self, 5. * m->stacks);
            if (b.recording()) b.log(Style::info, b.label(self) + " 收回霜印，恢复 " +
                std::to_string(static_cast<int>(gain)) + " MP");
        }
    });
}
} // namespace

HeroSpec guard() {
    return {0x011, "荆棘守卫", 218, {22, 28, 10, 30, 0, 3},
            {{0x1101, "盾击", false, Target::enemy, 42, 24, 100, bash},
             {0x1102, "挥剑", true, Target::enemy, 25, 0, 24, strike}}, thorns};
}

HeroSpec mage() {
    return {0x012, "霜印术士", 254, {24, 15, 20, 31, 0, 4},
            {{0x1201, "霜潮", false, Target::tile, 43, 28, 96, mark},
             {0x1202, "杖击", true, Target::enemy, 24, 0, 24, strike}}, harvest};
}

std::optional<Action> choose(const Battle& b, Side side) {
    for (const auto& h : b.team(side).units) {
        if (!b.alive(h.id)) continue;
        for (const auto& skill : h.spec.skills)
            for (const auto& target : b.team(opposite(side)).units) {
                if (!b.alive(target.id)) continue;
                Action a{h.id, skill.id, skill.target == Target::tile ?
                    Aim{Tile{target.id.side, target.id.slot}} : Aim{target.id}};
                if (b.rejection(side, a).empty()) return a;
            }
    }
    return {};
}
} // namespace adventure::training
