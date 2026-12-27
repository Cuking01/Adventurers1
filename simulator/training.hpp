#pragma once

#include "battle.hpp"

namespace adventure::training {

class TrainingGuard final : public Hero {
public:
    TrainingGuard(HeroContext ctx)
        : Hero(ctx) {}
private:
    void initialize() override;
    void cast(const Action&) override;
};

class TrainingMage final : public Hero {
public:
    TrainingMage(HeroContext ctx)
        : Hero(ctx) {}
private:
    void initialize() override;
    void cast(const Action&) override;
};

HeroSpec guard();
HeroSpec mage();
std::optional<Action> choose(const Battle& battle, Side side);
}
