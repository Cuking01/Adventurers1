#include <algorithm>
#include <ranges>
#include <type_traits>
#include <vector>

struct Unit { int rank, id; };

int main() {
    Unit a[] = {{7,1}, {5,2}, {5,3}, {2,4}};
    Unit b[] = {{7,5}, {5,6}, {4,7}};
    Unit merged[7]{};
    auto high = std::ranges::greater{};
    auto m = std::ranges::merge(a, b, merged, high, &Unit::rank, &Unit::rank);
    if (m.in1 != a + 4 || m.in2 != b + 3 || m.out != merged + 7) return -1;
    int expected[] = {1, 5, 2, 3, 6, 7, 4};
    if (!std::ranges::equal(merged, expected, {}, &Unit::id)) return -2;
    auto w = std::ranges::set_union(a, b, merged, high, &Unit::rank, &Unit::rank);
    if (w.out != merged + 5 || merged[0].id != 1 || merged[2].id != 3 || merged[3].id != 7) return -5;
    int small[] = {5, 5};
    Unit remove[] = {{5, 8}, {5, 9}};
    auto diff = std::ranges::set_difference(a, remove, merged, high, &Unit::rank, &Unit::rank);
    if (diff.in != a + 4 || diff.out != merged + 2 || merged[0].id != 1 || merged[1].id != 4) return -6;
    if (!std::ranges::includes(a, small, high, &Unit::rank)) return -7;
    auto more = std::ranges::merge(std::vector<int>{2}, small, expected);
    static_assert(std::is_same_v<decltype(more.in1), std::ranges::dangling>);
    return more.in2 == small + 2 && more.out == expected + 3 ? expected[0] + expected[2] : -8;
}
