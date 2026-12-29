#include <algorithm>
#include <type_traits>
#include <vector>
int main() {
    int a[] = {1, 2, 3, 4, 5};
    int b[] = {7, 8};
    auto pair = std::ranges::swap_ranges(a, b);
    if (pair.in1 != a + 2 || pair.in2 != b + 2) return -1;
    auto tail = std::ranges::rotate(a, a + 2);
    if (tail.begin() != a + 3 || *tail.begin() != 7) return -2;
    if (std::ranges::reverse(tail) != a + 5 || a[4] != 7) return -3;
    auto d = std::ranges::remove(std::vector<int>{1, 2}, 1);
    static_assert(std::is_same_v<decltype(d), std::ranges::dangling>);
    return a[0] * 100 + a[3] * 10 + a[4];
}
