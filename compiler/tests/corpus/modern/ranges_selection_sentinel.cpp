#include <algorithm>
#include <iterator>
#include <ranges>

struct Stop {
    const int* end;
};
constexpr bool operator==(const int* pos, Stop stop) {
    return pos == stop.end;
}

struct Window {
    int* first;
    int* last;
    constexpr int* begin() const { return first; }
    constexpr Stop end() const { return {last}; }
};

int main() {
    int order[] = {4, 6, 1, 3, 7, 2, 5, 99};
    Window window{order, order + 7};
    if (std::ranges::partial_sort(window, order + 2) != order + 7) return -1;
    if (order[0] != 1 || order[1] != 2 || order[7] != 99) return -2;
    if (std::ranges::nth_element(order, order + 4, window.end()) != order + 7) return -3;
    if (order[4] != 5 || order[7] != 99) return -4;
    if (std::ranges::sort(order, Stop{order + 7}, std::ranges::greater{}) != order + 7) return -5;
    if (order[0] != 7 || order[6] != 1 || order[7] != 99) return -6;
    auto reversed = std::ranges::subrange(std::rbegin(order), std::rend(order));
    auto result = std::ranges::partial_sort(reversed, reversed.begin() + 2);
    if (result != reversed.end() || order[7] != 1 || order[6] != 2) return -7;
    return 10 * order[6] + order[7];
}
