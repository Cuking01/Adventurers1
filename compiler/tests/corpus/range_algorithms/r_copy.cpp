#include <algorithm>
#include <iterator>
#include <type_traits>
#include <vector>
int main() {
    int a[] = {2, 4, 6}, b[7]{};
    auto first = std::ranges::copy(a, b);
    if (first.in != a + 3 || first.out != b + 3) return -1;
    auto second = std::ranges::copy_backward(b, b + 3, b + 4);
    if (second.in != b + 3 || second.out != b + 1) return -2;
    auto third = std::ranges::reverse_copy(a, b + 4);
    if (third.in != a + 3 || third.out != b + 7) return -3;
    auto tail = std::ranges::copy_n(a, -4, b);
    if (tail.in != a || tail.out != b) return -4;
    std::vector<int> out;
    auto r = std::ranges::copy(std::vector<int>{3, 5}, std::back_inserter(out));
    static_assert(std::is_same_v<decltype(r.in), std::ranges::dangling>);
    *r.out = 7;
    return b[2] + b[4] + b[6] + out[0] + out[2];
}
