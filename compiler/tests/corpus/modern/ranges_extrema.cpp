#include <algorithm>
#include <array>
#include <ranges>
#include <type_traits>

struct Hero {
    int rank;
    int slot;
};

constexpr int limits() {
    const Hero team[] = {{3, 1}, {9, 2}, {1, 3}, {1, 4}, {9, 5}, {6, 6}, {3, 7}};
    auto both = std::ranges::minmax_element(team, {}, &Hero::rank);
    auto [low, high] = std::ranges::minmax_element(team, team + 7, std::ranges::greater{}, &Hero::rank);
    return 1000 * both.min->slot + 100 * both.max->slot + 10 * low->slot + high->slot;
}
static_assert(limits() == 3524);

int main() {
    int ties[] = {4, 4, 4, 4, 4};
    auto both = std::ranges::minmax_element(ties);
    if (both.min != ties || both.max != ties + 4) return -1;
    if (std::ranges::max_element(ties) != ties) return -2;
    auto empty = std::ranges::minmax_element(ties, ties + 0);
    if (empty.min != ties || empty.max != ties) return -3;
    auto expired = std::ranges::minmax_element(std::array<int, 2>{2, 8});
    static_assert(std::is_same_v<decltype(expired.min), std::ranges::dangling>);
    static_assert(std::is_same_v<decltype(expired.max), std::ranges::dangling>);
    return limits();
}
