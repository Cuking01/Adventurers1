#pragma once

#include "heroes.hpp"

namespace adventure::client { class IceStickView; }

namespace adventure::heroes {

class IceStick final : public Hero {
    friend class client::IceStickView;
public:
    struct Parameters {
        BasicAttack attack;
        double slow, refund;
        Tick duration;
        double boltDamage, rainDamage, ultimateDamage;
        Tick stun;
    };

    IceStick(HeroContext ctx, Parameters params)
        : Hero(ctx), params_(params) {}

private:
    const Parameters params_;
    void initialize() override;
    void cast(const Action&) override;
    void hit(SkillId, UnitId, double damage, int count, Tick stun = 0);
};

} // namespace adventure::heroes
