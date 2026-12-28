#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>

constexpr bool empty() {
    std::span<int> none;
    auto end = none.end();
    if (std::ranges::sort(none) != end) return false;
    if (std::ranges::nth_element(none, end) != end) return false;
    return std::ranges::partial_sort(none.begin(), end, end) == end;
}
static_assert(empty());

int main() {
    using Owner = std::array<int, 4>;
    using View = std::span<int>;
    auto lost = std::ranges::sort(Owner{1, 4, 2, 3});
    static_assert(std::is_same_v<decltype(lost), std::ranges::dangling>);
    Owner items{6, 8, 2, 4};
    auto mid = items.begin() + 2;
    auto drop = std::ranges::partial_sort(std::move(items), mid);
    static_assert(std::is_same_v<decltype(drop), std::ranges::dangling>);
    if (items[0] != 2 || items[1] != 4) return -1;
    auto kept = std::ranges::nth_element(View(items), View(items).begin() + 2);
    static_assert(std::is_same_v<decltype(kept), View::iterator>);
    if (kept != View(items).end() || items[2] != 6) return -2;
    if (std::ranges::nth_element(items, items.end()) != items.end()) return -3;
    if (std::ranges::partial_sort(items, items.begin()) != items.end()) return -4;
    std::ranges::partial_sort(items, items.end(), std::ranges::greater{});
    return items.front() * 10 + items.back() + (empty() ? 100 : 0);
}
