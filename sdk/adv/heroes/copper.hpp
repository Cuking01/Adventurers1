#pragma once
#include <adv/hero.hpp>

namespace game::copper {
class Hero : public game::Hero {
public:
    static constexpr unsigned typeId = 0x101;
    explicit Hero(unsigned unit) : game::Hero(unit) {}
    Skill passive() const { return skill(typeId << 3); }
    Skill sword() const { return skill((typeId << 3) | 1); }
    Skill charge() const { return skill((typeId << 3) | 2); }
    Skill taunt() const { return skill((typeId << 3) | 3); }
    Skill gale() const { return skill((typeId << 3) | 4); }
    Result<Buff> fortitude() const { return find(0x10100, id()); }
    Result<Buff> armorBreak(game::Hero target) const { return target.find(0x10102, id()); }
};
}
