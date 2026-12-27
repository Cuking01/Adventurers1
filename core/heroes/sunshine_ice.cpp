#include "sunshine_ice.hpp"

namespace adventure::heroes {

double SunshineIce::potential() const {
    if (!hiddenSince_) return stored_;
    return stored_ + (battle().tick() - *hiddenSince_) * params_.regen / tickRate;
}

void SunshineIce::initialize() {
    // Track the union of stealth intervals, including stealth granted by allies.
    effects.changed.add([this](const EffectEvent& event) {
        if (event.instance.kind != Kind::stealth || !event.boundary) return;
        if (event.change == EffectChange::applied) {
            hiddenSince_ = battle().tick();
        } else {
            stored_ = potential();
            hiddenSince_.reset();
            if (battle().recording() && battle().alive(id))
                battle().log(Style::info, battle().label(id) + " 结束潜行，潜能 " + displayNumber(stored_));
        }
    }, priority::intercept);
}

CastRules SunshineIce::rulesFor(const Action& a, CastRules rules) const {
    const auto* target = std::get_if<UnitId>(&a.aim);
    if (target && (a.skill == dagger || a.skill == assassinate))
        rules.ignoreTaunt = prey_ == *target || (a.skill == assassinate && effects.has(Kind::stealth));
    return rules;
}

std::string_view SunshineIce::extraCheck(const Action& a) const {
    if (a.skill != hunt) return {};
    if (prey_) return "猎物尚未阵亡";
    if (consumed_ + epsilon < params_.threshold) return "累计消耗潜能不足";
    return {};
}

double SunshineIce::spendPotential(bool strike) {
    const double available = potential();
    const double spent = std::min(available, params_.cap);
    // The later stealth exit must only credit time since this settlement.
    stored_ = available - spent;
    hiddenSince_ = battle().tick();
    consumed_ += spent;
    const double apGain = restoreAp(spent * params_.apPerPoint);
    const double refund = strike ? reduceCooldown(assassinate, spent * params_.secondsPerPoint) : 0;
    if (battle().recording())
        battle().log(Style::info, battle().label(id) + " 蛰伏消耗 " + displayNumber(spent) +
            " 潜能，累计 " + displayNumber(consumed_) + "，恢复 " + displayNumber(apGain) +
            " AP" + (strike ? "，刺杀返还 " + displayNumber(refund) + " 秒" : ""));
    return spent * params_.penetration;
}

void SunshineIce::attack(UnitId target, bool strike) {
    const bool hidden = effects.has(Kind::stealth);
    const double bonus = hidden ? spendPotential(strike) : 0;
    const double atk = stat(Stat::attack);
    double base = strike ? params_.flat + params_.ratio * atk : params_.attack.multiplier * atk;
    if (hidden) base *= strike ? params_.hiddenStrike : params_.hiddenAttack;
    DamageInfo info{id, target, strike ? assassinate : dagger, base};
    info.basic = !strike;
    info.criticalChance = strike ? 0 : params_.attack.crit;
    auto hit = battle().makeDamage(info);
    hit.penetration += bonus + (prey_ == target ? params_.preyPenetration : 0);
    if (!strike) hit.addition.add([this](const DamageResult&) {
        stored_ += params_.gain;
        if (battle().recording())
            battle().log(Style::info, battle().label(id) + " 普攻命中，潜能 " + displayNumber(potential()));
    });
    hit.act();
}

void SunshineIce::hide() {
    effects.purge(Sign::negative, Strength::strong, {Kind::stun, Kind::silence});
    const auto added = effects.add({Kind::stealth, id, battle().tick() + params_.duration, conceal});
    if (added && battle().recording())
        battle().log(Style::info, battle().label(id) + " 进入潜行，潜能 " + displayNumber(potential()));
}

void SunshineIce::mark(UnitId target) {
    prey_ = target;
    battle().hero(target).died.add([this](UnitId victim) { reward(victim); });
    if (battle().recording())
        battle().log(Style::info, battle().label(id) + " 锁定猎物 " + battle().label(target));
}

void SunshineIce::reward(UnitId victim) {
    if (prey_ != victim) return;
    prey_.reset();
    if (!battle().alive(id)) return;
    const double gain = restoreAp(params_.rewardAp);
    const double pursuit = reduceCooldown(hunt, params_.rewardSeconds);
    const double strike = reduceCooldown(assassinate, remainingCooldown(assassinate) * params_.rewardRatio);
    const double stealth = reduceCooldown(conceal, remainingCooldown(conceal) * params_.rewardRatio);
    if (battle().recording())
        battle().log(Style::info, battle().label(id) + " 猎物阵亡，恢复 " + displayNumber(gain) +
            " AP，追猎、刺杀、隐匿分别返还 " + displayNumber(pursuit) + "、" +
            displayNumber(strike) + "、" + displayNumber(stealth) + " 秒");
}

void SunshineIce::cast(const Action& a) {
    switch (a.skill) {
    case dagger: return attack(std::get<UnitId>(a.aim), false);
    case assassinate: return attack(std::get<UnitId>(a.aim), true);
    case conceal: return hide();
    case hunt: return mark(std::get<UnitId>(a.aim));
    default: throw std::logic_error("unknown SunshineIce skill");
    }
}

HeroSpec sunshine(const Tuning& t, const SkillPoints& p) {
    const int passive = p.rank(0), basicRank = p.rank(1), cut = p.rank(2), hide = p.rank(3), prey = p.rank(4);
    SunshineIce::Parameters params{
        t.value("ambush.regen", passive), t.value("ambush.cap", passive), t.value("ambush.pen", passive),
        t.value("ambush.apRefund", passive), t.value("ambush.cdRefund", passive),
        {t, basicRank}, t.value("dagger.potential", basicRank), t.value("dagger.hidden", basicRank),
        t.value("assassinate.flat", cut), t.value("assassinate.atk", cut), t.value("assassinate.hidden", cut),
        t.ticks("conceal.duration", hide), t.value("hunt.threshold", prey), t.value("hunt.pen", prey),
        t.value("hunt.apRefund", prey), t.value("hunt.cdRefund", prey), t.value("hunt.otherRefund", prey)
    };
    return {{sunshineId, "阳光加冰", 1750, {285, 50, 40, 85, 16, 0},
             {basic(dagger, t, basicRank),
              {assassinate, "刺杀", false, Target::enemy, t.value("assassinate.ap", cut), 0,
               t.value("assassinate.cd", cut), cut},
              {conceal, "隐匿", false, Target::none, t.value("conceal.ap", hide), 0,
               t.value("conceal.cd", hide), hide, 0,
               {.ignoreStun = true, .ignoreSilence = true, .breaksStealth = false}},
              {hunt, "最终追猎", false, Target::enemy, t.value("hunt.ap", prey), 0,
               t.value("hunt.cd", prey), prey, 0, {.ignoreTaunt = true, .breaksStealth = false}}},
             100, 60, 180 + t.value("conceal.maxAp", hide), 100, passive},
            [params](HeroContext ctx) { return makeHero<SunshineIce>(ctx, params); }};
}

} // namespace adventure::heroes
