#pragma once

#include "effects.hpp"
#include "formation.hpp"
#include "pool.hpp"
#include "random.hpp"
#include "trigger.hpp"
#include <concepts>
#include <memory>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace adventure {

inline constexpr int tickRate = 40;
inline constexpr double epsilon = 1e-8;
class Battle;
struct Tile { Side side; int slot; };
enum class Target { enemy, tile, none };
using Aim = std::variant<UnitId, Tile, std::monostate>;
enum class CastFailure : unsigned {
    none, actor, skill, stun, blind, silence, cooldown, resources, aim, special
};
struct Action {
    UnitId actor;
    SkillId skill;
    Aim aim;
    // Opaque scalar parameters owned by the action, never addresses into script memory.
    std::vector<std::uint64_t> extra{};
};
using Strategy = std::function<std::optional<Action>(const Battle&, Side)>;

struct CastRules {
    bool ignoreStun = false, ignoreSilence = false, ignoreBlind = false;
    bool ignoreTaunt = false, breaksStealth = true;
};
struct SkillCost { double ap, mp, cooldown; };
struct CastEvent { Action action; SkillCost paid; };
struct Skill {
    SkillId id;
    std::string name;
    bool basic;
    Target target;
    double ap, mp;
    double cooldown; // Seconds, including sub-tick fractions.
    int rank = 0;
    double initialCooldown = 0;
    CastRules rules{};
    // Check shape and value ranges before any callbacks can interpret the payload.
    bool (*acceptExtra)(std::span<const std::uint64_t>) = nullptr;
    bool accepts(std::span<const std::uint64_t> words) const {
        return acceptExtra ? acceptExtra(words) : words.empty();
    }
};
struct HeroConfig {
    unsigned type;
    std::string name;
    double maxHp;
    Attributes stats;
    std::vector<Skill> skills;
    double initialMp = 100, initialAp = 100, maxAp = 100, maxMp = 100;
    int passiveRank = 0;
};

enum class DamageType { physical, magic, pure };
enum class Origin { direct, indirect };
struct DamageInfo {
    UnitId source, target;
    SkillId skill;
    double base;
    DamageType type = DamageType::physical;
    Origin origin = Origin::direct;
    double criticalChance = 0;
    Modifier modifier{};
    bool cancelled = false;
    double penetration = 0, penetrationRatio = 0;
    bool basic = false, area = false;
};
struct DamageResult {
    DamageInfo damage;
    double amount = 0, lost = 0;
    bool hit = false, critical = false, lethal = false;
};
struct Fatal { const DamageInfo& damage; double saveHp = 0; };

// Only the current hit owns callbacks. Results retain a value snapshot.
struct DamageBuild {
    DamageInfo& damage;
    Trigger<const DamageResult>& addition;
};

class Damage final : public DamageInfo {
    friend class Battle;
    Battle& battle_;
    const UnitId attacker_, victim_;
    bool resolved_ = false;
    Damage(Battle& battle, DamageInfo info, Trigger<const DamageResult>&& callbacks)
        : DamageInfo(info), battle_(battle), attacker_(source), victim_(target),
          addition(std::move(callbacks)) {}
public:
    Damage(const Damage&) = delete;
    Damage(Damage&&) = delete;
    Trigger<const DamageResult> addition;
    DamageResult act();
};

struct HeroContext {
    Battle& battle;
    UnitId id;
    const HeroConfig& config;
    std::pmr::memory_resource* pool;
};

class Hero {
    Battle& battle_;
    std::vector<double> readyAt_; // Absolute logical seconds.
    double remainingAt(std::size_t index) const;
    friend class Battle;
    struct QueryScope;
    mutable const QueryScope* activeQuery_ = nullptr;
    virtual void initialize() {}
    virtual void cast(const Action&) = 0;
    // Pure queries. The actor and skill are known, but the aim is not validated yet.
    virtual CastRules rulesFor(const Action&, CastRules defaults) const { return defaults; }
    virtual void adjustCost(const Action&, CostModifiers&) const {}
    // Runs only after all standard checks, including the target.
    virtual std::string_view extraCheck(const Action&) const { return {}; }
    SkillCost evaluateCost(const Action&, const Skill&, std::vector<BuffId>* consume) const;

protected:
    explicit Hero(HeroContext context);
    Battle& battle() { return battle_; }
    const Battle& battle() const { return battle_; }

public:
    virtual ~Hero() = default;
    Hero(const Hero&) = delete;
    Hero& operator=(const Hero&) = delete;

    const UnitId id;
    const HeroConfig spec;
    double hp, mp, ap;
    Effects effects;
    // Payment and cooldown are committed. The skill body has not run yet.
    Trigger<const CastEvent> usedSkill;
    // Intercept or modify this hit without redirecting it.
    Trigger<Damage> beforeDamage;
    // Decide saveHp without changing the victim's HP or life state, even indirectly.
    Trigger<Fatal> beforeDeath;
    // Confirmed death of this unit, before the battlefield-wide notification.
    Trigger<const UnitId> died;
    // Committed snapshot. Nested reactions can change the live battlefield.
    Trigger<const DamageResult> damaged, dealt;
    // Prepare only this hit. Do not retain the build context or spend hit charges.
    Trigger<DamageBuild> buildDamage;
    Damage makeDamage(UnitId target, SkillId skill, double base,
                      DamageType type = DamageType::physical, Origin origin = Origin::direct,
                      bool area = false);
    SkillCost cost(const Action&) const;
    double restoreAp(double amount);
    double restoreMp(double amount);
    double remainingCooldown(SkillId skill) const { return remainingAt(skillIndex(skill)); }
    double reduceCooldown(SkillId skill, double seconds);
    std::vector<std::optional<Tick>> lastCast;
    std::size_t skillIndex(SkillId id) const;
    double stat(Stat s) const;
};

struct HeroDeleter {
    std::pmr::memory_resource* pool{};
    void (*destroy)(Hero*, std::pmr::memory_resource*) noexcept = nullptr;
    void operator()(Hero* hero) const noexcept { destroy(hero, pool); }
};
using HeroPtr = std::unique_ptr<Hero, HeroDeleter>;

// Retain the concrete allocation size and alignment even through a Hero pointer.
template<std::derived_from<Hero> T, class... Args>
HeroPtr makeHero(HeroContext context, Args&&... args) {
    auto* pool = context.pool;
    std::pmr::polymorphic_allocator<> alloc(pool);
    auto* instance = alloc.new_object<T>(context, std::forward<Args>(args)...);
    return HeroPtr(instance, {pool, [](Hero* h, std::pmr::memory_resource* resource) noexcept {
        std::pmr::polymorphic_allocator<>(resource).delete_object(static_cast<T*>(h));
    }});
}

// The factory belongs to the reusable lineup, never to a running hero.
struct HeroSpec : HeroConfig {
    std::function<HeroPtr(HeroContext)> create;
};

class Team {
    friend class Battle;
    std::array<HeroPtr, Formation::capacity> slots_{};

    Hero& at(int slot) {
        if (!line.contains(slot)) throw std::out_of_range("unoccupied hero slot");
        return *slots_[slot];
    }

public:
    Formation line{0};
    const Hero& at(int slot) const {
        if (!line.contains(slot)) throw std::out_of_range("unoccupied hero slot");
        return *slots_[slot];
    }
    auto units() const {
        return std::views::iota(0, line.size)
             | std::views::transform([this](int slot) -> const Hero& { return at(slot); });
    }
};

enum class Outcome { running, red, blue, draw };
enum class Style { info, action, damage, death, warning };
std::string displayNumber(double value);
struct Line { Tick tick; Style style; std::string text; };
struct Options {
    Seed seed = 1;
    std::optional<Side> first{};
    bool record = true;
    Tick limit = 100 * tickRate;
};

class Battle {
    friend class Damage;
    friend class Hero;
    struct CastPlan {
        std::size_t index{};
        SkillCost cost{};
        CastRules rules{};
        std::vector<BuffId> consume;
    };
    struct Check { CastFailure failure{}; std::string_view message{}; };
    Check validate(Side, const Action&, CastPlan*) const;
    std::string_view targetError(const Action&, Target, CastRules) const;
    DamageResult resolve(Damage& hit);
    BattlePool pool_; // Destroyed last, after all pmr clients.
    Tick tick_ = 0;
    BuffIndex buffs_{&pool_};
    std::array<Team, 2> teams_;
    Options options_;
    RandomStream random_;
    Side first_;
    Outcome outcome_ = Outcome::running;
    bool stepping_ = false;
    int depth_ = 0;
    std::vector<Line> report_;

    bool finishPhase();
    void act(Side side, const Action& action);
    void regen(Side side);
    void confirmDeath(UnitId id);
    void finish(Outcome result);

public:
    Battle(const std::vector<HeroSpec>& red, const std::vector<HeroSpec>& blue, Options options = {});
    Battle(const Battle&) = delete;
    Battle(Battle&&) = delete;
    Battle& operator=(const Battle&) = delete;
    Battle& operator=(Battle&&) = delete;
    Events events;
    // Queued after death is locked, before final effect cleanup.
    Trigger<const UnitId> died;

    // Only for committed game logic, never for previews or validation.
    bool chance(double probability);
    int randomInt(int low, int high); // Inclusive.
    // Construct once per script instance. Starts at block zero.
    RandomStream scriptRandom(Side side) const {
        return RandomStream(options_.seed, side == Side::red ? 1 : 2);
    }
    Tick tick() const { return tick_; }
    double seconds() const { return static_cast<double>(tick_) / tickRate; }
    Side active() const { return tick_ % 2 ? opposite(first_) : first_; }
    Outcome outcome() const { return outcome_; }
    const Team& team(Side side) const { return teams_.at(static_cast<unsigned>(side)); }
    const Buff* buff(BuffId id) const { return buffs_.find(id); }
    bool alive(UnitId id) const { return team(id.side).line.alive(id.slot); }
    const Hero& hero(UnitId id) const { return team(id.side).at(id.slot); }
    Hero& hero(UnitId id) { return teams_.at(static_cast<unsigned>(id.side)).at(id.slot); }

    std::string label(UnitId id) const;
    void log(Style style, std::string text);
    bool recording() const { return options_.record; }
    const auto& report() const { return report_; }
    Tick limit() const { return options_.limit; }
    Side first() const { return first_; }
    bool canTarget(const Action&) const;
    bool canTarget(UnitId actor, UnitId target, bool ignoreTaunt = false) const;
    std::vector<UnitId> area(Tile first, int width) const;
    // Empty means legal. The scheduler repeats this check after strategy selection.
    CastFailure failure(const Action& a) const { return validate(a.actor.side, a, nullptr).failure; }
    std::string_view rejection(Side side, const Action& action) const;
    double restoreAp(UnitId id, double amount);
    double restoreMp(UnitId id, double amount);
    double heal(UnitId id, double amount);
    Damage makeDamage(DamageInfo info);
    DamageResult deal(DamageInfo damage, std::function<void(const DamageResult&)> onHit = {});
    void forfeit(Side loser);
    Outcome step(const Strategy& strategy);
    Outcome run(const Strategy& red, const Strategy& blue);
};

} // namespace adventure
