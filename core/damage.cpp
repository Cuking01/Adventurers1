#include "battle.hpp"
#include <cmath>

namespace adventure {

void Battle::confirmDeath(UnitId id) {
    if (recording()) log(Style::death, label(id) + " 阵亡");
    died.emit(id);
    hero(id).effects.clear();
}

DamageResult Battle::deal(Damage d, std::function<void(const DamageResult&)> onHit) {
    if (depth_ >= 64) throw std::runtime_error("damage depth exceeded");
    ++depth_;
    struct Reset { int& depth; ~Reset() { --depth; } } reset{depth_};

    const UnitId target = d.target;
    if (!alive(target)) return {d};
    beforeDamage.emit(d, [&] { return d.cancelled || !alive(target); });
    if (d.target != target) throw std::logic_error("cannot retarget pending damage");
    if (d.cancelled || !alive(target)) {
        if (recording()) log(Style::info, label(target) + " 避开了伤害");
        return {d};
    }

    auto& victim = hero(target);
    DamageResult result{d};
    result.hit = true;
    result.critical = d.criticalChance > 0 && random_() / 4294967296. < d.criticalChance;
    const double resist = d.type == DamageType::pure ? 0 :
        victim.stat(d.type == DamageType::physical ? Stat::armor : Stat::magicResist);
    result.amount = std::max(0., d.modifier.apply(d.base)) * (result.critical ? 2 : 1)
                    / (1 + resist / 100);
    const double previous = victim.hp;
    const double remaining = previous - result.amount;
    if (remaining < epsilon) {
        Fatal fatal{d};
        beforeDeath.emit(fatal, [&] { return fatal.saveHp >= epsilon || !alive(target); });
        if (!alive(target)) return {d};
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
    if (onHit) onHit(result);
    damaged.emit(result);
    dealt.emit(result);
    return result;
}

} // namespace adventure
