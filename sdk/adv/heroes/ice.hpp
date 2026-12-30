#pragma once
#include <adv/hero.hpp>

namespace game::ice {
class Hero : public game::Hero {
public:
    static constexpr unsigned typeId = 0x102;
    explicit Hero(unsigned unit) : game::Hero(unit) {}
    Skill passive() const { return skill(typeId << 3); }
    Skill staff() const { return skill((typeId << 3) | 1); }
    Skill frostBolt() const { return skill((typeId << 3) | 2); }
    Skill iceRain() const { return skill((typeId << 3) | 3); }
    Skill ultimate() const { return skill((typeId << 3) | 4); }
    Result<Buff> chill(game::Hero target) const { return target.find(0x10200, id()); }
};
}
