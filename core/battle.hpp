#pragma once

#include "effects.hpp"
#include "formation.hpp"
#include "pool.hpp"
#include "trigger.hpp"
#include <random>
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
struct Action { UnitId actor; SkillId skill; Aim aim; };
using Strategy = std::function<std::optional<Action>(const Battle&, Side)>;

struct Skill {
    SkillId id;
    std::string name;
    bool basic;
    Target target;
    double ap, mp;
    Tick cooldown;
    std::function<void(Battle&, const Action&)> cast;
    Tick initialCooldown = 0;
};
struct HeroSpec {
    unsigned type;
    std::string name;
    double maxHp;
    Attributes stats;
    std::vector<Skill> skills;
    std::function<void(Battle&, UnitId)> setup{};
    double initialMp = 100, initialAp = 100, maxAp = 100, maxMp = 100;
};
struct Hero {
    Hero(UnitId id, const HeroSpec& spec, std::pmr::memory_resource* pool);
    UnitId id;
    HeroSpec spec;
    double hp, mp, ap;
    Effects effects;
    std::vector<Tick> readyAt;
    std::vector<std::optional<Tick>> lastCast;
    std::size_t skillIndex(SkillId id) const;
    double stat(Stat s) const { return effects.evaluate(s, spec.stats.at(static_cast<unsigned>(s))); }
};
struct Team {
    Formation line{0};
    std::vector<Hero> units;
};

enum class DamageType { physical, magic, pure };
enum class Origin { direct, indirect };
struct Damage {
    UnitId source, target;
    SkillId skill;
    double base;
    DamageType type = DamageType::physical;
    Origin origin = Origin::direct;
    double criticalChance = 0;
    Modifier modifier{};
    bool cancelled = false;
};
struct DamageResult {
    Damage damage;
    double amount = 0, lost = 0;
    bool hit = false, critical = false, lethal = false;
};
struct Fatal { const Damage& damage; double saveHp = 0; };

enum class Outcome { running, red, blue, draw };
enum class Style { info, action, damage, death, warning };
std::string displayNumber(double value);
struct Line { Tick tick; Style style; std::string text; };
struct Options {
    std::uint32_t seed = 1;
    std::optional<Side> first{};
    bool record = true;
    Tick limit = 100 * tickRate;
};

class Battle {
    BattlePool pool_; // Destroyed last, after all pmr clients.
    std::array<Team, 2> teams_;
    Options options_;
    std::mt19937 random_;
    Side first_;
    Tick tick_ = 0;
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
    Events events;
    Trigger<Damage> beforeDamage;
    Trigger<Fatal> beforeDeath;
    Trigger<const DamageResult> damaged, dealt;
    Trigger<const UnitId> died;

    Tick tick() const { return tick_; }
    Side active() const { return tick_ % 2 ? opposite(first_) : first_; }
    Outcome outcome() const { return outcome_; }
    const Team& team(Side side) const { return teams_.at(static_cast<unsigned>(side)); }
    bool alive(UnitId id) const { return team(id.side).line.alive(id.slot); }
    const Hero& hero(UnitId id) const { return team(id.side).units.at(id.slot); }
    Hero& hero(UnitId id) { return teams_.at(static_cast<unsigned>(id.side)).units.at(id.slot); }

    std::string label(UnitId id) const;
    void log(Style style, std::string text);
    bool recording() const { return options_.record; }
    const auto& report() const { return report_; }
    bool canTarget(UnitId actor, UnitId target) const;
    std::vector<UnitId> area(Tile first, int width) const;
    // Empty means legal. The scheduler repeats this check after strategy selection.
    std::string_view rejection(Side side, const Action& action) const;
    double restoreMp(UnitId id, double amount);
    double heal(UnitId id, double amount);
    DamageResult deal(Damage damage, std::function<void(const DamageResult&)> onHit = {});
    Outcome step(const Strategy& strategy);
    Outcome run(const Strategy& red, const Strategy& blue);
};

} // namespace adventure
