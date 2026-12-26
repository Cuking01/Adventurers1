#pragma once

#include "battle.hpp"
#include "skill_points.hpp"
#include <istream>
#include <map>

namespace adventure::heroes {

inline constexpr unsigned copperId = 0x101, iceId = 0x102;
enum SkillCode : SkillId {
    fortitude = 0x10100, sword, charge, taunt, gale,
    chill = 0x10200, staff, bolt, rain, ultimate
};

// Read once before starting a batch. Skills capture their selected values by value.
class Tuning {
    std::map<std::string, std::array<double, 3>, std::less<>> rows_;
public:
    explicit Tuning(std::istream& input);
    double value(std::string_view key, int rank) const;
    Tick ticks(std::string_view key, int rank) const;
};

HeroSpec copper(const Tuning&, const SkillPoints&);
HeroSpec ice(const Tuning&, const SkillPoints&);
Skill basic(SkillId, const Tuning&, int rank);

} // namespace adventure::heroes
