#include <array>
#include <iterator>
#include <numeric>

constexpr int sum() {
    int values[] = {1, 2, 3, 4};
    std::array<int, 3> weights{2, 3, 4};
    const auto* p = std::begin(values);
    auto last = std::end(values);
    int out = std::accumulate(p, p + (last - p), 0);
    return out + std::inner_product(weights.begin(), weights.end(), p, 0);
}
static_assert(sum() == 30);
int main() {
    return sum();
}
