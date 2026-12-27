#include "battle.hpp"
#include <cmath>

namespace adventure {

void Battle::confirmDeath(UnitId id) {
    if (recording()) log(Style::death, label(id) + " 阵亡");
    hero(id).died.emit(id);
    died.emit(id);
    hero(id).effects.clearOnDeath();
}

Damage Hero::makeDamage(UnitId target, SkillId skill, double base, DamageType type,
                        Origin origin, bool area) {
    DamageInfo info{id, target, skill, base, type, origin};
    info.area = area;
    return battle().makeDamage(info);
}

Damage Battle::makeDamage(DamageInfo info) {
    const auto source = info.source, target = info.target;
    Trigger<const DamageResult> additions(&pool_);
    DamageBuild build{info, additions};
    hero(source).buildDamage.emit(build);
    if (info.source != source || info.target != target)
        throw std::logic_error("cannot redirect damage during construction");
    return Damage(*this, info, std::move(additions));
}

DamageResult Battle::deal(DamageInfo info, std::function<void(const DamageResult&)> onHit) {
    auto damage = makeDamage(info);
    if (onHit) damage.addition.add(std::move(onHit));
    return damage.act();
}

DamageResult Damage::act() {
    if (std::exchange(resolved_, true)) throw std::logic_error("damage already resolved");
    if (source != attacker_ || target != victim_) throw std::logic_error("cannot redirect damage");
    return battle_.resolve(*this);
}

DamageResult Battle::resolve(Damage& d) {
    if (depth_ >= 64) throw std::runtime_error("damage depth exceeded");
    ++depth_;
    struct Reset { int& depth; ~Reset() { --depth; } } reset{depth_};

    const UnitId target = d.target;
    if (!alive(target)) return {d};
    auto& victim = hero(target);
    victim.beforeDamage.emit(d, [&] { return d.cancelled || !alive(target); });
    if (d.target != target || d.source != d.attacker_) throw std::logic_error("cannot retarget pending damage");
    if (d.cancelled || !alive(target)) {
        if (recording()) log(Style::info, label(target) + " 避开了伤害");
        return {d};
    }

    DamageResult result{d};
    result.hit = true;
    result.critical = chance(d.criticalChance);
    const double resist = d.type == DamageType::pure ? 0 :
        std::max(0., victim.stat(d.type == DamageType::physical ? Stat::armor : Stat::magicResist)
                      * (1 - std::clamp(d.penetrationRatio, 0., 1.)) - std::max(0., d.penetration));
    result.amount = std::max(0., d.modifier.apply(d.base)) * (result.critical ? 2 : 1)
                    / (1 + resist / 100);
    const double previous = victim.hp;
    const double remaining = previous - result.amount;
    if (remaining < epsilon) {
        Fatal fatal{d};
        victim.beforeDeath.emit(fatal, [&] { return fatal.saveHp >= epsilon || !alive(target); });
        if (!alive(target) || victim.hp != previous)
            throw std::logic_error("beforeDeath changed victim HP or life state");
        if (fatal.saveHp >= epsilon) victim.hp = std::min(victim.hp, fatal.saveHp);
        else {
            result.lethal = true;
            teams_[static_cast<unsigned>(target.side)].line.fallen[target.slot] = true;
            // Reserve the death notification before reflections can cause another death.
            events.later([this, target] { confirmDeath(target); });
        }
    }
    if (result.lethal) victim.hp = 0;
    else if (remaining >= epsilon) victim.hp = remaining;
    result.lost = previous - victim.hp;
    if (recording()) {
        auto hpText = victim.hp > 0 && victim.hp < .01 ? "<0.01" : displayNumber(victim.hp);
        log(Style::damage, label(d.source) + (d.origin == Origin::direct ? " 命中 " : " 间接命中 ") +
            label(target) + (result.critical ? "，暴击 " : "，伤害 ") +
            displayNumber(result.amount) + "，剩余 HP " + hpText);
    }
    d.addition.emit(result);
    victim.damaged.emit(result);
    hero(result.damage.source).dealt.emit(result);
    return result;
}

} // namespace adventure
