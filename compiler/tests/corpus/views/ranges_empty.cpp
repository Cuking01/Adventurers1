#include <algorithm>
#include <array>
#include <initializer_list>
#include <ranges>
#include <span>
#include <string_view>

constexpr bool empty_ranges() {
    std::array<int, 0> rows{};
    if (std::ranges::cdata(rows) != rows.data()) return false;
    if (std::ranges::crbegin(rows) != std::ranges::crend(rows)) return false;
    std::span<const int> empty;
    if (std::ranges::data(empty.subspan(0)) != empty.data()) return false;
    auto first = std::ranges::rbegin(empty);
    auto last = std::ranges::rend(empty);
    if (std::ranges::lower_bound(first, last, 3) != last) return false;
    if (std::ranges::distance(first, last) != 0) return false;
    std::string_view label;
    if (std::ranges::ssize(label) != 0 || std::ranges::rbegin(label) != std::ranges::rend(label))
        return false;
    std::initializer_list<int> candidates{};
    if (std::ranges::data(candidates) != candidates.begin()) return false;
    return std::ranges::rbegin(candidates) == std::ranges::rend(candidates);
}
static_assert(empty_ranges());
int main() {
    return empty_ranges();
}
