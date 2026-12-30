#pragma once
#include <adv/hero.hpp>

namespace game::sunshine {
class Hero : public game::Hero {
public:
    static constexpr unsigned typeId = 0x103;
    explicit Hero(unsigned unit) : game::Hero(unit) {}
    Skill passive() const { return skill(typeId << 3); }
    Skill dagger() const { return skill((typeId << 3) | 1); }
    Skill assassinate() const { return skill((typeId << 3) | 2); }
    Skill conceal() const { return skill((typeId << 3) | 3); }
    Skill hunt() const { return skill((typeId << 3) | 4); }
    Result<double> potential() const {
        unsigned data[2] = {id(), 0};
        return detail::query<double>(sys::hero + typeId, data, 2);
    }
    SysStatus getpotential(double& out) const {
        unsigned data[2] = {id(), 0};
        return detail::read(sys::hero + typeId, data, 2, out);
    }
    Result<double> spendLimit() const {
        unsigned data[2] = {id(), 1};
        return detail::query<double>(sys::hero + typeId, data, 2);
    }
    SysStatus getspendLimit(double& out) const {
        unsigned data[2] = {id(), 1};
        return detail::read(sys::hero + typeId, data, 2, out);
    }
    Result<double> consumedPotential() const {
        unsigned data[2] = {id(), 2};
        return detail::query<double>(sys::hero + typeId, data, 2);
    }
    SysStatus getconsumedPotential(double& out) const {
        unsigned data[2] = {id(), 2};
        return detail::read(sys::hero + typeId, data, 2, out);
    }
    Result<unsigned> prey() const {
        unsigned data[2] = {id(), 3};
        return detail::query<unsigned>(sys::hero + typeId, data, 2);
    }
    SysStatus getprey(unsigned& out) const {
        unsigned data[2] = {id(), 3};
        return detail::read(sys::hero + typeId, data, 2, out);
    }
};
}
