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

Hero::Hero(UnitId unit, const HeroSpec& config, std::pmr::memory_resource* pool)
    : id(unit), spec(config), hp(spec.maxHp), mp(spec.initialMp), ap(spec.initialAp),
      effects(pool), lastCast(spec.skills.size()) {
    if (!(hp >= epsilon && mp >= 0 && mp <= spec.maxMp && ap >= 0 && ap <= spec.maxAp))
        throw std::invalid_argument("invalid initial resources");
    for (const auto& skill : spec.skills) {
        readyAt.push_back(skill.initialCooldown);
        if (!skill.cast || skill.ap < 0 || skill.mp < 0 || skill.cooldown < 0 || skill.initialCooldown < 0 ||
            std::ranges::count(spec.skills, skill.id, &Skill::id) != 1)
            throw std::invalid_argument("invalid skill");
    }
}

std::size_t Hero::skillIndex(SkillId id) const {
    auto skill = std::ranges::find(spec.skills, id, &Skill::id);
    if (skill == spec.skills.end()) throw std::invalid_argument("unknown skill");
    return skill - spec.skills.begin();
}

Battle::Battle(const std::vector<HeroSpec>& red, const std::vector<HeroSpec>& blue, Options options)
    : options_(options), random_(options.seed),
      first_(options.first ? *options.first : (random_() & 1 ? Side::blue : Side::red)),
      events(&pool_), beforeDamage(&pool_), beforeDeath(&pool_), damaged(&pool_),
      dealt(&pool_), died(&pool_) {
    if (options.limit <= 0) throw std::invalid_argument("invalid time limit");
    for (Side side : {Side::red, Side::blue}) {
        const auto& specs = side == Side::red ? red : blue;
        if (specs.empty() || specs.size() > Formation::capacity)
            throw std::invalid_argument("team size must be 1..5");
        auto& t = teams_[static_cast<unsigned>(side)];
        t.units.reserve(specs.size());
        for (const auto& spec : specs)
            t.units.emplace_back(UnitId{side, t.line.size++}, spec, &pool_);
    }
    if (recording()) log(Style::info, "种子 " + std::to_string(options.seed) +
                        (first_ == Side::red ? "，红方先手" : "，蓝方先手"));
    for (auto& t : teams_)
        for (auto& h : t.units)
            if (h.spec.setup) h.spec.setup(*this, h.id);
}

std::string Battle::label(UnitId id) const {
    return (id.side == Side::red ? "红" : "蓝") + std::to_string(id.slot + 1) + hero(id).spec.name;
}

void Battle::log(Style style, std::string text) {
    if (recording()) report_.push_back({tick_, style, std::move(text)});
}

bool Battle::canTarget(UnitId actor, UnitId target) const {
    if (!alive(actor) || actor.side == target.side || !alive(target)) return false;
    const auto& effects = hero(target).effects;
    if (effects.has(Kind::stealth)) return false;
    if (effects.has(Kind::taunt)) return true;
    for (const auto& h : team(target.side).units)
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

std::string_view Battle::rejection(Side side, const Action& a) const {
    if (a.actor.side != side || !alive(a.actor)) return "行动者无效";
    const auto& h = hero(a.actor);
    const auto& skills = h.spec.skills;
    auto skill = std::ranges::find(skills, a.skill, &Skill::id);
    if (skill == skills.end()) return "未知技能";
    if (h.effects.has(Kind::stun)) return "眩晕";
    if (skill->basic && h.effects.has(Kind::blind)) return "致盲";
    if (!skill->basic && h.effects.has(Kind::silence)) return "沉默";
    if (h.readyAt[skill - skills.begin()] > tick_) return "冷却中";
    if (h.ap + epsilon < skill->ap || h.mp + epsilon < skill->mp) return "资源不足";
    if (skill->target == Target::none) {
        if (!std::holds_alternative<std::monostate>(a.aim)) return "无需指定目标";
    } else if (skill->target == Target::tile) {
        auto tile = std::get_if<Tile>(&a.aim);
        if (!tile || tile->side != opposite(side) || !team(tile->side).line.contains(tile->slot))
            return "位置无效";
    } else {
        auto target = std::get_if<UnitId>(&a.aim);
        if (!target || !canTarget(a.actor, *target)) return "目标不可选";
    }
    return {};
}

void Battle::act(Side side, const Action& a) {
    if (auto reason = rejection(side, a); !reason.empty()) {
        if (recording()) log(Style::warning, (side == Side::red ? "红方行动失败，" : "蓝方行动失败，")
                              + std::string(reason));
        return;
    }
    auto& h = hero(a.actor);
    const auto& skills = h.spec.skills;
    auto skill = std::ranges::find(skills, a.skill, &Skill::id);
    h.ap = std::max(0., h.ap - skill->ap);
    h.mp = std::max(0., h.mp - skill->mp);
    h.lastCast[skill - skills.begin()] = tick_;
    h.readyAt[skill - skills.begin()] = tick_ + skill->cooldown;
    if (recording()) {
        auto description = label(h.id);
        if (auto unit = std::get_if<UnitId>(&a.aim)) description += " 对 " + label(*unit);
        if (auto tile = std::get_if<Tile>(&a.aim))
            description += " 对敌方第" + std::to_string(tile->slot + 1) + "格";
        log(Style::action, description + " 使用「" + skill->name +
            "」，剩余 AP " + displayNumber(h.ap) + "，MP " + displayNumber(h.mp));
    }
    skill->cast(*this, a);
}

double Battle::heal(UnitId id, double amount) {
    if (!alive(id) || amount <= 0) return 0;
    auto& h = hero(id);
    const double old = h.hp;
    h.hp = std::min(h.spec.maxHp, old + amount * h.effects.healingFactor());
    return h.hp - old;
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
    for (auto& h : teams_[static_cast<unsigned>(side)].units) {
        if (!alive(h.id)) continue;
        heal(h.id, h.stat(Stat::hpRegen) * interval);
        restoreMp(h.id, h.stat(Stat::mpRegen) * interval);
        if (!h.effects.has(Kind::stun))
            h.ap = std::min(h.spec.maxAp, h.ap + h.stat(Stat::agility) * interval);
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

Outcome Battle::step(const Strategy& strategy) {
    if (stepping_ || depth_) throw std::logic_error("recursive battle step");
    if (outcome_ != Outcome::running) return outcome_;
    stepping_ = true;
    struct Reset { bool& flag; ~Reset() { flag = false; } } reset{stepping_};
    for (auto& t : teams_)
        for (auto& h : t.units) h.effects.expire(tick_);
    events.advance(tick_);
    if (finishPhase()) return outcome_;
    const auto side = active();
    // Each side's first opportunity uses its exact starting resources.
    if (tick_ >= 2) regen(side);
    if (finishPhase()) return outcome_;
    if (strategy)
        if (auto action = strategy(*this, side)) act(side, *action);
    if (!finishPhase() && ++tick_ >= options_.limit) finish(Outcome::draw);
    return outcome_;
}

Outcome Battle::run(const Strategy& red, const Strategy& blue) {
    while (outcome_ == Outcome::running) step(active() == Side::red ? red : blue);
    return outcome_;
}

} // namespace adventure
