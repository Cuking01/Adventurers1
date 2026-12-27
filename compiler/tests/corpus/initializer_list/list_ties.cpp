#include <algorithm>
struct Score {
    int key, id;
};
struct ByKey {
    constexpr bool operator()(const Score& a, const Score& b) const { return a.key < b.key; }
};
int main() {
    auto low = std::min({Score{7, 1}, Score{4, 2}, Score{4, 3}}, ByKey{});
    auto high = std::max({Score{7, 4}, Score{7, 5}, Score{4, 6}}, ByKey{});
    auto both = std::minmax({Score{7, 1}, Score{2, 2}, Score{2, 3}, Score{7, 4}}, ByKey{});
    return low.id * 1000 + high.id * 100 + both.first.id * 10 + both.second.id;
}
