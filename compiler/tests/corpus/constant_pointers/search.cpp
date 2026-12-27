#include <algorithm>
#include <array>

struct Cheaper {
    constexpr bool operator()(int a, int b) const { return a < b; }
};
constexpr std::array<int, 6> costs{1, 3, 3, 4, 7, 8};

constexpr int choices(int budget) {
    auto first = costs.begin();
    auto last = costs.end();
    if (!std::binary_search(first, last, budget, Cheaper{})) return -1;
    auto low = std::lower_bound(first, last, budget, Cheaper{});
    auto high = std::upper_bound(first, last, budget, Cheaper{});
    return (low - first) * 10 + (high - low);
}
static_assert(choices(3) == 12 && choices(5) == -1);
int main() {
    return choices(8);
}
