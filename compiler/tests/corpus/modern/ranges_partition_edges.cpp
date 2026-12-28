#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>

constexpr bool live(int hp) {
    return hp > 0;
}
constexpr int run() {
    std::span<int> none;
    if (!std::ranges::partition(none, live).empty()) return -1;
    if (!std::ranges::is_partitioned(none, live)) return -2;
    if (std::ranges::partition_point(none, live) != none.end()) return -3;
    int hp[] = {1, 3, 2};
    auto alive = std::ranges::partition(hp, hp + 3, live);
    if (alive.begin() != hp + 3 || !alive.empty()) return -4;
    if (std::ranges::partition_point(hp, hp + 3, live) != hp + 3) return -5;
    int dead[] = {0, 0, 0};
    auto gone = std::ranges::partition(std::span<int>(dead), live);
    if (gone.size() != 3 || std::ranges::partition_point(dead, live) != dead) return -6;
    return 10 * gone.size() + 3;
}
static_assert(run() == 33);
int main() {
    using Owner = std::array<int, 3>;
    using Filter = decltype(std::ranges::partition);
    using Pred = decltype(&live);
    static_assert(!std::is_invocable_v<Filter, const Owner&, Pred>);
    static_assert(std::is_invocable_v<Filter, Owner&, Pred>);
    auto removed = std::ranges::partition(Owner{0, 1, 2}, live);
    auto split = std::ranges::partition_point(Owner{1, 1, 0}, live);
    static_assert(std::is_same_v<decltype(removed), std::ranges::dangling>);
    static_assert(std::is_same_v<decltype(split), std::ranges::dangling>);
    if (!std::ranges::is_partitioned(Owner{1, 0, 0}, live)) return -1;
    return run();
}
