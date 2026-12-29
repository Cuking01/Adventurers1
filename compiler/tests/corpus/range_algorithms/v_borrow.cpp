#include <algorithm>
#include <ranges>
#include <type_traits>
#include <vector>

int main() {
    int a[] = {1, 4, 7, 2};
    auto live = std::ranges::find(a | std::views::drop(1), 4);
    if (*live != 4) return -1;
    auto pred = [](int x) { return x > 2; };
    auto expired = std::ranges::find(a | std::views::filter(pred), 4);
    static_assert(std::is_same_v<decltype(expired), std::ranges::dangling>);
    auto also = std::ranges::find(std::views::all(std::vector<int>{2, 4}), 4);
    static_assert(std::is_same_v<decltype(also), std::ranges::dangling>);
    auto rev = a | std::views::filter(pred) | std::views::take(2) | std::views::reverse;
    int r = 0;
    for (int n : rev) r = 10 * r + n;
    return r;
}
