#pragma once

#include "heroes.hpp"

namespace adventure::client { class SunshineIceView; }

namespace adventure::heroes {

class SunshineIce final : public Hero {
    friend class client::SunshineIceView;
public:
    struct Parameters {
        double regen, cap, penetration, apPerPoint, secondsPerPoint;
        BasicAttack attack;
        double gain, hiddenAttack;
        double flat, ratio, hiddenStrike;
        Tick duration;
        double threshold, preyPenetration, rewardAp, rewardSeconds, rewardRatio;
    };

    SunshineIce(HeroContext ctx, Parameters params) : Hero(ctx), params_(params) {}
    double potential() const;
    double spendLimit() const { return params_.cap; }
    double consumedPotential() const { return consumed_; }
    std::optional<UnitId> prey() const { return prey_; }

private:
    const Parameters params_;
    double stored_ = 0, consumed_ = 0;
    std::optional<Tick> hiddenSince_;
    std::optional<UnitId> prey_;

    void initialize() override;
    CastRules rulesFor(const Action&, CastRules) const override;
    std::string_view extraCheck(const Action&) const override;
    void cast(const Action&) override;
    double spendPotential(bool strike);
    void attack(UnitId target, bool strike);
    void hide();
    void mark(UnitId target);
    void reward(UnitId victim);
};

} // namespace adventure::heroes
