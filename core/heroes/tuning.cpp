#include "heroes.hpp"
#include <cmath>
#include <sstream>

namespace adventure::heroes {

Tuning::Tuning(std::istream& input) {
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream row(line.substr(0, line.find('#')));
        std::string name, extra;
        if (!(row >> name)) continue;
        std::array<double, 3> values;
        for (auto& n : values)
            if (!(row >> n) || !std::isfinite(n) || n < 0 || n > 100000)
                throw std::invalid_argument("数值无效 " + name);
        if (row >> extra || !rows_.emplace(name, values).second)
            throw std::invalid_argument("配置行重复或过长 " + name);
    }
}

double Tuning::value(std::string_view key, int rank) const {
    auto it = rows_.find(key);
    if (it == rows_.end()) throw std::invalid_argument("缺少配置 " + std::string(key));
    return it->second.at(rank);
}

Tick Tuning::ticks(std::string_view key, int rank) const {
    return static_cast<Tick>(std::lround(value(key, rank) * tickRate));
}

Skill basic(SkillId id, const Tuning& t, int rank) {
    const auto multiplier = t.value("basic.atk", rank);
    const auto crit = t.value("basic.crit", rank);
    return {id, "普通攻击", true, Target::enemy, t.value("basic.ap", rank), 0,
            t.ticks("basic.cd", rank), [multiplier, crit](Battle& b, const Action& a) {
        b.deal({a.actor, std::get<UnitId>(a.aim), a.skill, multiplier * b.hero(a.actor).stat(Stat::attack),
                DamageType::physical, Origin::direct, crit});
    }};
}
} // namespace adventure::heroes
