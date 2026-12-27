#include "training.hpp"

namespace adventure::training {
namespace {
void strike(Battle& b, const Action& a) {
    DamageInfo hit{a.actor, std::get<UnitId>(a.aim), a.skill, b.hero(a.actor).stat(Stat::attack),
            DamageType::physical, Origin::direct, .2};
    hit.basic = true;
    b.deal(hit);
}

} // namespace

void TrainingGuard::cast(const Action& a) {
    auto& b = battle();
    if (a.skill == 0x1102) return strike(b, a);
    if (a.skill != 0x1101) throw std::logic_error("unknown guard skill");
    const UnitId target = std::get<UnitId>(a.aim);
    b.deal({a.actor, target, a.skill, 36}, [&](const DamageResult& hit) {
        if (!hit.lethal && b.hero(target).effects.add({Kind::stun, a.actor, b.tick() + 16, a.skill}))
            if (b.recording()) b.log(Style::info, b.label(target) + " 眩晕 0.4 秒");
    });
}

void TrainingGuard::initialize() {
    auto& b = battle();
    damaged.add([&b, this](const DamageResult& hit) {
        const auto& d = hit.damage;
        if (d.origin != Origin::direct || !b.alive(d.source)) return;
        if (b.recording()) b.log(Style::info, b.label(id) + " 触发「荆棘」");
        b.deal({id, d.source, 0x1100, hit.lost * .25, DamageType::pure, Origin::indirect});
    });
}

void TrainingMage::cast(const Action& a) {
    auto& b = battle();
    if (a.skill == 0x1202) return strike(b, a);
    if (a.skill != 0x1201) throw std::logic_error("unknown mage skill");
    for (auto target : b.area(std::get<Tile>(a.aim), 3)) {
        auto& marks = b.hero(target).effects;
        auto* existing = marks.find(Kind::trainingMark, a.actor);
        const int stacks = existing ? existing->stacks : 0;
        auto hit = makeDamage(target, a.skill, 46. + stacks * 8, DamageType::magic, Origin::direct, true);
        hit.addition.add([&](const DamageResult&) {
            const Tick until = b.tick() + 160;
            if (auto* m = marks.find(Kind::trainingMark, a.actor)) {
                m->stacks = std::min(3, m->stacks + 1);
                m->expires = until;
            } else {
                marks.add({Kind::trainingMark, a.actor, until, a.skill, Sign::negative,
                             Strength::medium, 1, 0, {{Stat::agility, {.decrease = .08}}}});
            }
            if (auto* mark = marks.find(Kind::trainingMark, a.actor); mark && b.recording())
                b.log(Style::info, b.label(target) + " 的霜印叠至 " +
                      std::to_string(mark->stacks) + " 层");
        });
        hit.act();
    }
}

void TrainingMage::initialize() {
    auto& b = battle();
    b.died.add([&b, this](UnitId victim) {
        if (!b.alive(id)) return;
        if (auto* m = b.hero(victim).effects.find(Kind::trainingMark, id)) {
            const auto gain = restoreMp(5. * m->stacks);
            if (b.recording()) b.log(Style::info, b.label(id) + " 收回霜印，恢复 " +
                std::to_string(static_cast<int>(gain)) + " MP");
        }
    });
}

HeroSpec guard() {
    return {{0x011, "荆棘守卫", 218, {22, 28, 10, 30, 0, 3},
             {{0x1101, "盾击", false, Target::enemy, 42, 24, 2.5},
              {0x1102, "挥剑", true, Target::enemy, 25, 0, .6}}},
            makeHero<TrainingGuard>};
}

HeroSpec mage() {
    return {{0x012, "霜印术士", 254, {24, 15, 20, 31, 0, 4},
             {{0x1201, "霜潮", false, Target::tile, 43, 28, 2.4},
              {0x1202, "杖击", true, Target::enemy, 24, 0, .6}}},
            makeHero<TrainingMage>};
}

std::optional<Action> choose(const Battle& b, Side side) {
    for (const auto& h : b.team(side).units()) {
        if (!b.alive(h.id)) continue;
        for (const auto& skill : h.spec.skills)
            for (const auto& target : b.team(opposite(side)).units()) {
                if (!b.alive(target.id)) continue;
                Action a{h.id, skill.id, skill.target == Target::tile ?
                    Aim{Tile{target.id.side, target.id.slot}} : Aim{target.id}};
                if (b.rejection(side, a).empty()) return a;
            }
    }
    return {};
}
} // namespace adventure::training
