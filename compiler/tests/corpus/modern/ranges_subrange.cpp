#include <algorithm>
#include <array>
#include <ranges>
#include <type_traits>

struct Action {
    int tick;
    int power;
};

constexpr int effects() {
    Action table[] = {{1, 4}, {3, 7}, {3, 5}, {3, 6}, {8, 2}};
    auto group = std::ranges::equal_range(table, 3, {}, &Action::tick);
    if (group.size() != 3 || group.empty()) return -1;
    auto [first, last] = std::ranges::equal_range(table, table + 5, 3, {}, &Action::tick);
    if (first != group.begin() || last != group.end()) return -2;
    int total = 0;
    for (const auto& effect : group)
        total += effect.power;
    auto best =
        std::ranges::max_element(std::ranges::equal_range(table, 3, {}, &Action::tick), {}, &Action::power);
    return 10 * total + best->power;
}
static_assert(effects() == 187);

int main() {
    int keys[] = {1, 2, 2, 3, 5};
    std::ranges::subrange tail(keys + 1, keys + 5);
    auto missing = std::ranges::equal_range(tail, 4);
    if (!missing.empty() || missing.begin() != keys + 4) return -3;
    auto expired = std::ranges::equal_range(std::array<int, 2>{2, 8}, 2);
    static_assert(std::is_same_v<decltype(expired), std::ranges::dangling>);
    static_assert(
        std::is_same_v<std::ranges::borrowed_subrange_t<decltype(tail)>, std::ranges::subrange<int*>>);
    return effects() + std::ranges::size(tail);
}
