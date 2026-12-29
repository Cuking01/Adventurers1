#include <algorithm>
#include <functional>
#include <numeric>
#include <optional>
#include <type_traits>
#include <vector>

int main() {
    int a[] = {42, 2, 3};
    auto sum = std::plus<int>{};
    auto empty = std::ranges::fold_left_first_with_iter(a, a, sum);
    static_assert(std::is_same_v<decltype(empty), std::ranges::in_value_result<int*, std::optional<int>>>);
    if (empty.in != a || empty.value || std::ranges::fold_right_last(a, a, sum)) return -1;
    auto single = std::ranges::fold_left_first_with_iter(a, a + 1, sum);
    if (single.in != a + 1 || !single.value || *single.value != 42) return -2;
    auto left = std::ranges::fold_left_with_iter(std::vector<int>{10, 2, 3}, 8, sum);
    static_assert(std::is_same_v<decltype(left.in), std::ranges::dangling>);
    auto first = std::ranges::fold_left_first_with_iter(std::vector<int>{11, 8}, sum);
    static_assert(std::is_same_v<decltype(first.in), std::ranges::dangling>);
    auto next = std::ranges::iota(std::vector<int>(3), 39);
    static_assert(std::is_same_v<decltype(next.out), std::ranges::dangling>);
    if (next.value != 42 || !first.value) return -3;
    return left.value + *first.value;
}
