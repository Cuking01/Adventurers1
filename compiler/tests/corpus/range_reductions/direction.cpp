#include <algorithm>
#include <functional>
#include <numeric>

int main() {
    int values[] = {10, 4, 2};
    auto diff = std::minus<int>{};
    auto l = std::ranges::fold_left(values, 100, diff);
    auto r = std::ranges::fold_right(values, 100, diff);
    if (l != 84 || r != -92) return -1;
    auto first = std::ranges::fold_left_first(values, diff);
    auto last = std::ranges::fold_right_last(values, diff);
    if (!first || *first != 4 || !last || *last != 8) return -2;
    auto fill = std::ranges::iota(values, 13);
    if (fill.out != values + 3 || fill.value != 16) return -3;
    auto result = std::ranges::fold_left_with_iter(values, values + 3, 0, std::plus<int>{});
    if (result.in != values + 3) return -4;
    return result.value;
}
