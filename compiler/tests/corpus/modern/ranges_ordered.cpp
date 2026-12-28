#include <algorithm>
#include <ranges>

struct Fire {
    int tick;
    int actor;
};

constexpr int at_tick(int tick) {
    const Fire actions[] = {{3, 1}, {6, 2}, {6, 3}, {11, 1}, {14, 2}};
    auto first = std::ranges::lower_bound(actions, tick, {}, &Fire::tick);
    auto last = std::ranges::upper_bound(actions, tick, {}, &Fire::tick);
    auto ready = std::ranges::binary_search(actions, tick, {}, &Fire::tick);
    if (!std::ranges::is_sorted(actions, {}, &Fire::tick)) return -1;
    return 100 * std::ranges::distance(std::ranges::begin(actions), first) +
           10 * std::ranges::distance(first, last) + ready;
}
static_assert(at_tick(6) == 121);
static_assert(at_tick(2) == 0);
static_assert(at_tick(15) == 500);

int main() {
    int descending[] = {9, 8, 8, 5, 4, 4, 2};
    auto begin = std::ranges::lower_bound(descending, 8, std::ranges::greater{});
    auto end = std::ranges::upper_bound(descending, descending + 7, 8, std::ranges::greater{});
    auto stop = std::ranges::is_sorted_until(descending, std::ranges::greater{});
    if (stop != descending + 7 || std::ranges::distance(begin, end) != 2) return -1;
    if (std::ranges::binary_search(descending, 3, std::ranges::greater{})) return -2;
    descending[3] = 10;
    if (std::ranges::is_sorted(descending, std::ranges::greater{})) return -3;
    return at_tick(6) + (std::ranges::is_sorted_until(descending, std::ranges::greater{}) - descending);
}
