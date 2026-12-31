#pragma once
#include "training.hpp"

namespace adventure::training {
struct ParameterHero final : Hero {
    explicit ParameterHero(HeroContext c) : Hero(c) {}
    void adjustCost(const Action& action, CostModifiers& cost) const override {
        cost.ap.add = action.extra.at(0);
    }
    void cast(const Action& action) override {
        battle().restoreMp(id, action.extra.at(4));
    }
};

inline HeroSpec parameterGuard() {
    auto spec = training::guard();
    spec.create = makeHero<ParameterHero>;
    spec.skills[1].acceptExtra = [](std::span<const std::uint64_t> words) {
        return words.size() >= 5 && words.size() <= 12 && words.front() < 10 && words.back() <= 50;
    };
    spec.initialMp = 0;
    return spec;
}
} // namespace adventure::training
