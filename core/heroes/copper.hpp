#pragma once

#include "heroes.hpp"

namespace adventure::client { class CopperView; }

namespace adventure::heroes {

class Copper final : public Hero {
    friend class client::CopperView;
public:
    struct Parameters {
        BasicAttack attack;
        double reduction;
        Tick keep;
        double flat, ratio, armorBreak;
        Tick breakTime, tauntTime;
        double galeBase, perStack;
    };

    Copper(HeroContext ctx, Parameters params)
        : Hero(ctx), params_(params) {}

private:
    const Parameters params_;
    void initialize() override;
    void cast(const Action&) override;
    void chargeSlash(UnitId);
    void protect();
    void unleash(Tile);
};

} // namespace adventure::heroes
