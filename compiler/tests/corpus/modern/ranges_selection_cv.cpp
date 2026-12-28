#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <type_traits>
using A = std::array<int, 4>;
using S = std::span<const int>;
using M = std::span<int>;
using Sort = decltype(std::ranges::sort);
using Select = decltype(std::ranges::partial_sort);
static_assert(std::is_invocable_v<Sort, A&>);
static_assert(!std::is_invocable_v<Sort, const A&>);
static_assert(!std::is_invocable_v<Sort, S>);
static_assert(std::is_invocable_v<Sort, const M&>);
static_assert(!std::is_invocable_v<Select, S, S::iterator>);
static_assert(!std::is_invocable_v<Select, const int*, const int*, const int*>);
int main() {
    A queue{4, 9, 2, 8};
    const M active(queue);
    const auto end = std::ranges::partial_sort(active, active.begin() + 2);
    return end == active.end() ? queue[0] * 10 + queue[1] : -1;
}
