#include <algorithm>
#include <array>
#include <functional>
#include <ranges>

struct Unit {
    int slot;
    int hp;
    bool active;

    constexpr bool injured() const { return hp < 20; }
};

constexpr int choose() {
    std::array<Unit, 5> team{{{1, 45, true}, {2, 10, false}, {3, 40, true}, {4, 10, true}, {5, 45, false}}};
    auto first = std::ranges::find(team, 10, &Unit::hp);
    auto inactive = std::ranges::find_if_not(team, &Unit::active);
    auto wounded = std::ranges::find_if(team, &Unit::injured);
    if (first != inactive || first != wounded) return -1;
    auto weak = std::ranges::min_element(team, {}, &Unit::hp);
    auto strong = std::ranges::max_element(team, {}, &Unit::hp);
    if (weak != first || strong != team.begin()) return -2;
    auto last = std::ranges::min_element(team, std::ranges::greater{}, &Unit::slot);
    auto rich = std::ranges::count_if(team, [](int hp) { return hp >= 40; }, &Unit::hp);
    auto tied = std::ranges::count(team, 10, &Unit::hp);
    return 1000 * last->slot + 100 * weak->slot + 10 * rich + tied;
}

static_assert(choose() == 5232);
int main() {
    return choose();
}
