#include <array>

struct Cost {
    int amount;
    constexpr int rank(int bonus) const { return amount + bonus; }
};

constexpr std::array<Cost, 3> costs{{{2}, {5}, {8}}};
static_assert(costs.size() == 3);
static_assert(costs[1].amount == 5 && costs.front().rank(3) == 5);
static_assert(costs.back().amount == 8);

constexpr int scale(int bonus) {
    auto adjusted = costs;
    adjusted[1].amount += 3;
    auto& last = adjusted.back();
    last.amount *= 2;
    return adjusted[1].rank(bonus) + last.amount;
}
static_assert(scale(1) == 25 && costs[1].amount == 5);
int main() {
    return scale(2) + costs[0].amount;
}
