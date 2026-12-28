#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <type_traits>
using Team = std::array<int, 4>;
static_assert(!std::is_invocable_v<decltype(std::ranges::make_heap), const Team&>);
static_assert(std::is_invocable_v<decltype(std::ranges::is_heap), const Team&>);

struct End {
    const int* stop;
};
bool operator==(const int* x, End end) {
    return x == end.stop;
}

int main() {
    auto temp = std::ranges::make_heap(Team{2, 4, 1, 3});
    auto pos = std::ranges::is_heap_until(Team{2, 4, 1, 3});
    static_assert(std::is_same_v<decltype(temp), std::ranges::dangling>);
    static_assert(std::is_same_v<decltype(pos), std::ranges::dangling>);
    if (std::ranges::is_heap(Team{2, 4, 1, 3})) return -1;
    std::span<int> empty;
    if (std::ranges::make_heap(empty) != empty.end() || !std::ranges::is_heap(empty)) return -2;
    if (std::ranges::sort_heap(empty) != empty.end() || std::ranges::is_heap_until(empty) != empty.end())
        return -3;
    int slots[] = {3, 7, 1, 2, 99};
    End end{slots + 4};
    if (std::ranges::is_heap_until(slots, end) != slots + 1) return -4;
    if (std::ranges::make_heap(slots, end) != end || !std::ranges::is_heap(slots, end)) return -5;
    auto kept = std::ranges::sort_heap(std::span<int>(slots, 4));
    if (kept != std::span<int>(slots, 4).end() || slots[4] != 99) return -6;
    return 10 * slots[0] + slots[3];
}
