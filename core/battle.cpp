#include "battle.hpp"
#include <cmath>
#include <charconv>

namespace adventure {

std::string displayNumber(double value) {
    char buffer[64];
    auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, 2);
    if (error != std::errc{}) return std::to_string(value);
    while (end > buffer && end[-1] == '0') --end;
    if (end > buffer && end[-1] == '.') --end;
    return {buffer, end};
}

Hero::Hero(HeroContext ctx)
    : battle_(ctx.battle), id(ctx.id), spec(ctx.config), hp(spec.maxHp), mp(spec.initialMp), ap(spec.initialAp),
      effects(ctx.battle.buffs_, id, ctx.battle.tick_), usedSkill(ctx.pool), beforeDamage(ctx.pool),
      beforeDeath(ctx.pool), died(ctx.pool), damaged(ctx.pool), dealt(ctx.pool), buildDamage(ctx.pool),
      lastCast(spec.skills.size()) {
    if (!(hp >= epsilon && mp >= 0 && mp <= spec.maxMp && ap >= 0 && ap <= spec.maxAp))
        throw std::invalid_argument("invalid initial resources");
    for (const auto& skill : spec.skills) {
        readyAt_.push_back(skill.initialCooldown);
        if (skill.ap < 0 || skill.mp < 0 || skill.cooldown < 0 || skill.initialCooldown < 0 ||
            !std::isfinite(skill.cooldown) || !std::isfinite(skill.initialCooldown) ||
            std::ranges::count(spec.skills, skill.id, &Skill::id) != 1)
            throw std::invalid_argument("invalid skill");
    }
}

// A stack of active reads per hero catches indirect cycles across units without
// allocating or maintaining a dependency graph. It never caches gameplay data.
struct Hero::QueryScope {
    const Hero& hero;
    std::variant<Stat, SkillId> key;
    const QueryScope* previous;

    QueryScope(const Hero& h, std::variant<Stat, SkillId> query)
        : hero(h), key(query), previous(h.activeQuery_) {
        for (auto* p = previous; p; p = p->previous)
            if (p->key == key)
                throw std::logic_error("cyclic attribute or skill cost query: " + h.spec.name);
        hero.activeQuery_ = this;
    }
    ~QueryScope() { hero.activeQuery_ = previous; }
};

double Hero::stat(Stat stat) const {
    const QueryScope scope(*this, stat);
    const double base = spec.stats.at(static_cast<unsigned>(stat));
    Modifier total;
    for (const auto& buff : effects.all()) {
        for (const auto& adjustment : buff.adjustments) {
            if (adjustment.stat != stat) continue;
            total.combine(adjustment.modifier, buff.stacks);
            if (adjustment.compute)
                total.combine(adjustment.compute({battle(), *this, buff}), 1);
        }
    }
    return std::max(0., total.apply(base));
}

std::size_t Hero::skillIndex(SkillId id) const {
    auto skill = std::ranges::find(spec.skills, id, &Skill::id);
    if (skill == spec.skills.end()) throw std::invalid_argument("unknown skill");
    return skill - spec.skills.begin();
}

Battle::Battle(const std::vector<HeroSpec>& red, const std::vector<HeroSpec>& blue, Options options)
    : options_(options), random_(options.seed),
      first_(options.first ? *options.first : (random_() & 1 ? Side::blue : Side::red)),
      events(&pool_), died(&pool_) {
    if (options.limit <= 0) throw std::invalid_argument("invalid time limit");
    for (Side side : {Side::red, Side::blue}) {
        const auto& specs = side == Side::red ? red : blue;
        if (specs.empty() || specs.size() > Formation::capacity)
            throw std::invalid_argument("team size must be 1..5");
        auto& t = teams_[static_cast<unsigned>(side)];
        for (const auto& spec : specs) {
            if (!spec.create) throw std::invalid_argument("missing hero factory");
            const UnitId id{side, t.line.size};
            auto hero = spec.create({*this, id, spec, &pool_});
            if (!hero || hero->id != id || &hero->battle_ != this) throw std::invalid_argument("invalid hero instance");
            t.slots_[id.slot] = std::move(hero);
            ++t.line.size;
        }
    }
    if (recording()) log(Style::info, "种子 " + options.seed.str() +
                        (first_ == Side::red ? "，红方先手" : "，蓝方先手"));
    for (auto& t : teams_)
        for (int i = 0; i < t.line.size; ++i) t.at(i).initialize();
}

bool Battle::chance(double probability) {
    // Preserve the combat stream: every positive chance consumes one draw.
    return probability > 0 && static_cast<double>(random_() >> 11) * 0x1p-53 < probability;
}

int Battle::randomInt(int low, int high) {
    if (low > high) throw std::invalid_argument("empty random range");
    // Discard the short prefix so the accepted range is divisible by width.
    const std::uint64_t width = std::int64_t(high) - low + 1;
    const auto threshold = (std::uint64_t{0} - width) % width;
    std::uint64_t roll;
    do { roll = random_(); } while (roll < threshold);
    return static_cast<int>(low + static_cast<std::int64_t>(roll % width));
}

std::string Battle::label(UnitId id) const {
    return (id.side == Side::red ? "红" : "蓝") + std::to_string(id.slot + 1) + hero(id).spec.name;
}

void Battle::log(Style style, std::string text) {
    if (recording()) report_.push_back({tick_, style, std::move(text)});
}

bool Battle::canTarget(const Action& a) const {
    if (!alive(a.actor)) return false;
    const auto& h = hero(a.actor);
    auto skill = std::ranges::find(h.spec.skills, a.skill, &Skill::id);
    if (skill == h.spec.skills.end() || !skill->accepts(a.extra)) return false;
    return targetError(a, skill->target, h.rulesFor(a, skill->rules)).empty();
}

std::string_view Battle::targetError(const Action& a, Target kind, CastRules rules) const {
    if (kind == Target::none) {
        if (!std::holds_alternative<std::monostate>(a.aim)) return "无需指定目标";
    } else if (kind == Target::tile) {
        auto tile = std::get_if<Tile>(&a.aim);
        if (!tile || tile->side != opposite(a.actor.side) || !team(tile->side).line.contains(tile->slot))
            return "位置无效";
    } else {
        auto target = std::get_if<UnitId>(&a.aim);
        if (!target || !canTarget(a.actor, *target, rules.ignoreTaunt)) return "目标不可选";
    }
    return {};
}

bool Battle::canTarget(UnitId actor, UnitId target, bool ignoreTaunt) const {
    if (!alive(actor) || actor.side == target.side || !alive(target)) return false;
    const auto& effects = hero(target).effects;
    if (effects.has(Kind::stealth)) return false;
    if (ignoreTaunt || effects.has(Kind::taunt)) return true;
    for (const auto& h : team(target.side).units())
        if (alive(h.id) && h.effects.has(Kind::taunt) && !h.effects.has(Kind::stealth)) return false;
    return true;
}

std::vector<UnitId> Battle::area(Tile first, int width) const {
    std::vector<UnitId> result;
    const auto& line = team(first.side).line;
    if (!line.contains(first.slot)) return result;
    for (int i = first.slot; i < line.size && i - first.slot < width; ++i)
        if (line.alive(i)) result.push_back({first.side, i});
    return result;
}

SkillCost Hero::evaluateCost(const Action& a, const Skill& skill, std::vector<BuffId>* consume) const {
    const QueryScope scope(*this, skill.id);
    CostModifiers total;
    auto combine = [&](const CostModifiers& m, int stacks) {
        total.ap.combine(m.ap, stacks);
        total.mp.combine(m.mp, stacks);
        total.cooldown.combine(m.cooldown, stacks);
    };
    for (const auto& buff : effects.all()) {
        if (!buff.cost || (buff.cost->skill && *buff.cost->skill != skill.id)) continue;
        if (buff.cost->compute) {
            auto dynamic = buff.cost->compute({battle(), *this, buff}, a);
            if (!dynamic) continue;
            combine(*dynamic, 1);
        }
        combine(buff.cost->fixed, buff.stacks);
        if (consume && buff.cost->consumeOnCast) consume->push_back(buff.id);
    }
    adjustCost(a, total);
    const double cooldown = total.cooldown.apply(skill.cooldown);
    if (!std::isfinite(cooldown)) throw std::overflow_error("cooldown out of range");
    return {std::max(0., total.ap.apply(skill.ap)), std::max(0., total.mp.apply(skill.mp)),
            std::max(0., cooldown)};
}

SkillCost Hero::cost(const Action& a) const {
    if (a.actor != id) throw std::invalid_argument("wrong skill owner");
    const auto& skill = spec.skills[skillIndex(a.skill)];
    if (!skill.accepts(a.extra)) throw std::invalid_argument("invalid skill parameters");
    return evaluateCost(a, skill, nullptr);
}

double Hero::remainingAt(std::size_t index) const {
    const double left = readyAt_[index] - battle().seconds();
    return left > epsilon ? left : 0.;
}

double Hero::reduceCooldown(SkillId skill, double seconds) {
    const auto index = skillIndex(skill);
    const auto left = remainingAt(index);
    if (!(seconds > 0) || left == 0) return 0;
    if (left - seconds <= epsilon) {
        readyAt_[index] = battle().seconds();
        return left;
    }
    readyAt_[index] -= seconds;
    return seconds;
}

std::string_view Battle::rejection(Side side, const Action& a) const {
    return validate(side, a, nullptr).message;
}

Battle::Check Battle::validate(Side side, const Action& a, CastPlan* plan) const {
    if (a.actor.side != side || !alive(a.actor)) return {CastFailure::actor, "行动者无效"};
    const auto& h = hero(a.actor);
    const auto& skills = h.spec.skills;
    auto skill = std::ranges::find(skills, a.skill, &Skill::id);
    if (skill == skills.end()) return {CastFailure::skill, "未知技能"};
    if (!skill->accepts(a.extra)) return {CastFailure::special, "技能参数无效"};
    const auto rules = h.rulesFor(a, skill->rules);
    if (!rules.ignoreStun && h.effects.has(Kind::stun)) return {CastFailure::stun, "眩晕"};
    if (!rules.ignoreBlind && skill->basic && h.effects.has(Kind::blind)) return {CastFailure::blind, "致盲"};
    if (!rules.ignoreSilence && !skill->basic && h.effects.has(Kind::silence)) return {CastFailure::silence, "沉默"};
    if (h.remainingAt(skill - skills.begin()) > 0) return {CastFailure::cooldown, "冷却中"};
    const auto cost = h.evaluateCost(a, *skill, plan ? &plan->consume : nullptr);
    if (h.ap + epsilon < cost.ap || h.mp + epsilon < cost.mp) return {CastFailure::resources, "资源不足"};
    if (auto reason = targetError(a, skill->target, rules); !reason.empty())
        return {CastFailure::aim, reason};
    if (plan) {
        plan->index = skill - skills.begin();
        plan->cost = cost;
        plan->rules = rules;
    }
    if (auto reason = h.extraCheck(a); !reason.empty()) return {CastFailure::special, reason};
    return {};
}

void Battle::act(Side side, const Action& a) {
    CastPlan plan;
    if (auto reason = validate(side, a, &plan).message; !reason.empty()) {
        if (recording()) log(Style::warning, (side == Side::red ? "红方行动失败，" : "蓝方行动失败，")
                              + std::string(reason));
        return;
    }
    auto& h = hero(a.actor);
    const auto& skill = h.spec.skills[plan.index];
    const auto originalEffects = h.effects.latestId();
    h.ap = std::max(0., h.ap - plan.cost.ap);
    h.mp = std::max(0., h.mp - plan.cost.mp);
    h.lastCast[plan.index] = tick_;
    h.readyAt_[plan.index] = seconds() + plan.cost.cooldown;
    if (recording()) {
        auto description = label(h.id);
        if (auto unit = std::get_if<UnitId>(&a.aim)) description += " 对 " + label(*unit);
        if (auto tile = std::get_if<Tile>(&a.aim))
            description += " 对敌方第" + std::to_string(tile->slot + 1) + "格";
        log(Style::action, description + " 使用「" + skill.name +
            "」，剩余 AP " + displayNumber(h.ap) + "，MP " + displayNumber(h.mp));
    }
    for (auto id : plan.consume) h.effects.remove(id);
    h.usedSkill.emit({a, plan.cost});
    h.cast(a);
    if (plan.rules.breaksStealth && originalEffects) h.effects.breakStealth(originalEffects);
}

double Battle::heal(UnitId id, double amount) {
    if (!alive(id) || amount <= 0) return 0;
    auto& h = hero(id);
    const double old = h.hp;
    h.hp = std::min(h.spec.maxHp, old + amount * h.effects.healingFactor());
    return h.hp - old;
}

double Hero::restoreAp(double amount) { return battle().restoreAp(id, amount); }
double Hero::restoreMp(double amount) { return battle().restoreMp(id, amount); }

double Battle::restoreAp(UnitId id, double amount) {
    if (!alive(id) || amount <= 0) return 0;
    auto& h = hero(id);
    const double old = h.ap;
    h.ap = std::min(h.spec.maxAp, old + amount);
    return h.ap - old;
}

double Battle::restoreMp(UnitId id, double amount) {
    if (!alive(id) || amount <= 0) return 0;
    auto& h = hero(id);
    const double old = h.mp;
    h.mp = std::min(h.spec.maxMp, old + amount);
    return h.mp - old;
}

void Battle::regen(Side side) {
    constexpr double interval = 2. / tickRate;
    auto& t = teams_[static_cast<unsigned>(side)];
    for (int i = 0; i < t.line.size; ++i) {
        auto& h = t.at(i);
        if (!alive(h.id)) continue;
        heal(h.id, h.stat(Stat::hpRegen) * interval);
        restoreMp(h.id, h.stat(Stat::mpRegen) * interval);
        if (!h.effects.has(Kind::stun))
            h.restoreAp(h.stat(Stat::agility) * interval);
    }
}

void Battle::finish(Outcome result) {
    outcome_ = result;
    log(Style::info, result == Outcome::red ? "红方获胜" : result == Outcome::blue ? "蓝方获胜" :
        team(Side::red).line.anyAlive() ? "时间到，平局" : "双方全灭，平局");
}

bool Battle::finishPhase() {
    events.drain();
    bool red = team(Side::red).line.anyAlive(), blue = team(Side::blue).line.anyAlive();
    if (red && blue) return false;
    finish(red ? Outcome::red : blue ? Outcome::blue : Outcome::draw);
    return true;
}

void Battle::forfeit(Side loser) {
    if (outcome_ != Outcome::running) throw std::logic_error("battle already finished");
    finish(loser == Side::red ? Outcome::blue : Outcome::red);
}

Outcome Battle::step(const Strategy& strategy) {
    if (stepping_ || depth_) throw std::logic_error("recursive battle step");
    if (outcome_ != Outcome::running) return outcome_;
    stepping_ = true;
    struct Reset { bool& flag; ~Reset() { flag = false; } } reset{stepping_};
    for (auto& t : teams_)
        for (int i = 0; i < t.line.size; ++i) t.at(i).effects.expire(tick_);
    events.advance(tick_);
    if (finishPhase()) return outcome_;
    const auto side = active();
    // Each side's first opportunity uses its exact starting resources.
    if (tick_ >= 2) regen(side);
    if (finishPhase()) return outcome_;
    if (strategy) {
        auto action = strategy(*this, side);
        if (outcome_ != Outcome::running) return outcome_;
        if (action) act(side, *action);
    }
    if (!finishPhase() && ++tick_ >= options_.limit) finish(Outcome::draw);
    return outcome_;
}

Outcome Battle::run(const Strategy& red, const Strategy& blue) {
    while (outcome_ == Outcome::running) step(active() == Side::red ? red : blue);
    return outcome_;
}

} // namespace adventure
