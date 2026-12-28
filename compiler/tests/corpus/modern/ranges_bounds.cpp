#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <type_traits>

int main() {
    using Team = std::array<int, 4>;
    auto lost = std::ranges::upper_bound(Team{1, 4, 4, 5}, 4);
    auto past = std::ranges::is_sorted_until(Team{2, 3, 1, 4});
    static_assert(std::is_same_v<decltype(lost), std::ranges::dangling>);
    static_assert(std::is_same_v<decltype(past), std::ranges::dangling>);
    if (!std::ranges::binary_search(Team{1, 4, 4, 5}, 5)) return -1;

    std::span<const int> empty;
    if (!std::ranges::is_sorted(empty) || std::ranges::distance(empty) != 0) return -2;
    if (std::ranges::lower_bound(empty, 5) != empty.end()) return -3;
    if (std::ranges::upper_bound(empty, 5) != empty.end()) return -4;
    if (std::ranges::binary_search(empty, 5)) return -5;

    int values[] = {2, 3, 3, 4, 7};
    auto it = std::ranges::lower_bound(std::span<int>{values}, 3);
    auto after = std::ranges::upper_bound(std::span<int>{values}, 3);
    return 100 * *it + 10 * *after + std::ranges::distance(it, after);
}
