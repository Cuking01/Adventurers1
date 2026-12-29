#include <ranges>
#include <algorithm>
int main() {
    auto ids = std::views::iota(2, 7);
    int add = 3;
    auto twice = ids | std::views::transform([add](int n) { return n * 2 + add; });
    if (twice[2] != 11 || twice.size() != 5) return -1;
    int sum = 0;
    for (int n : twice) sum += n;
    return sum;
}
