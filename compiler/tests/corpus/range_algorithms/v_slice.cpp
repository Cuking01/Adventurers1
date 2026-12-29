#include <ranges>
#include <algorithm>
int main() {
    int a[] = {1, 2, 3, 4, 5};
    auto middle = a | std::views::drop(1) | std::views::take(3);
    if (middle.size() != 3 || middle[0] != 2 || middle[2] != 4) return -1;
    auto rev = middle | std::views::reverse;
    rev[0] = 7;
    if (a[3] != 7 || rev[2] != 2) return -2;
    auto none = a | std::views::drop(20);
    auto all = a | std::views::take(20);
    if (!none.empty() || all.size() != 5) return -3;
    return std::ranges::count(rev, 7);
}
