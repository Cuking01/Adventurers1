#include <algorithm>
constexpr int run(int x) {
    auto reverse = [](int a, int b) { return a > b; };
    auto bounds = std::minmax({x, 3, 7, 4});
    auto other = std::minmax({x, 3, 7, 4}, reverse);
    if (bounds.first != other.second || bounds.second != other.first) return -1;
    int lo = std::min({x, 3, 7, 4});
    int hi = std::max({x, 3, 7, 4});
    if (lo != std::max({x, 3, 7, 4}, reverse) || hi != std::min({x, 3, 7, 4}, reverse)) return -2;
    return lo * 10 + hi;
}
static_assert(run(2) == 27);
static_assert(std::min({4}) == 4 && std::max({8}) == 8);
int main() {
    return run(9) * 10 + run(3);
}
