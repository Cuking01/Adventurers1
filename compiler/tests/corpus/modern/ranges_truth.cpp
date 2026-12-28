#include <algorithm>
#include <array>
#include <functional>
#include <ranges>
#include <span>

struct Counting {
    int calls;
    bool operator()(int value) {
        ++calls;
        return value > 3;
    }
};

int main() {
    std::span<const int> none;
    Counting high{0};
    if (std::ranges::any_of(none, std::ref(high))) return -1;
    if (!std::ranges::all_of(none, std::ref(high))) return -2;
    if (!std::ranges::none_of(none, std::ref(high))) return -3;
    if (std::ranges::max_element(none) != none.end() || high.calls) return -4;

    int cost[] = {1, 2, 3, 4, 5};
    if (!std::ranges::any_of(cost, std::ref(high))) return -5;
    if (!std::ranges::none_of(cost, cost + 3, std::ref(high))) return -6;
    if (std::ranges::all_of(cost, std::ref(high))) return -7;
    if (!std::ranges::all_of(std::array<int, 2>{5, 7}, std::ref(high))) return -8;
    return 100 * high.calls + std::ranges::size(cost) * 10 + std::ranges::empty(none);
}
