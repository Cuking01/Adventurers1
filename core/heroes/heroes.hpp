#pragma once

#include "battle.hpp"
#include "skill_points.hpp"
#include <istream>
#include <map>

namespace adventure::heroes {

inline constexpr unsigned copperId = 0x101, iceId = 0x102, sunshineId = 0x103;
enum SkillCode : SkillId {
    fortitude = 0x10100, sword, charge, taunt, gale,
    chill = 0x10200, staff, bolt, rain, ultimate,
    ambush = 0x10300, dagger, assassinate, conceal, hunt
};

// Read once before starting a batch. Factories capture only the selected values.
class Tuning {
    std::map<std::string, std::array<double, 3>, std::less<>> rows_;
public:
    explicit Tuning(std::istream& input);
    double value(std::string_view key, int rank) const;
    Tick ticks(std::string_view key, int rank) const;
};

HeroSpec copper(const Tuning&, const SkillPoints&);
HeroSpec ice(const Tuning&, const SkillPoints&);
HeroSpec sunshine(const Tuning&, const SkillPoints&);
Skill basic(SkillId, const Tuning&, int rank);
struct BasicAttack {
    BasicAttack(const Tuning& t, int rank)
        : multiplier(t.value("basic.atk", rank)), crit(t.value("basic.crit", rank)) {}
    double multiplier, crit;
    void strike(Battle&, const Action&) const;
};

} // namespace adventure::heroes
