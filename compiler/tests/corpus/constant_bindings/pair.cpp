#include <utility>
constexpr std::pair<int, int> costs{4, 6};
constexpr int run(int factor) {
    auto [first, second] = costs;
    auto pair = std::make_pair(first * factor, second * factor);
    auto& [a, b] = pair;
    a += 1;
    b -= second;
    return pair.first * 10 + pair.second;
}
static_assert(run(2) == 96);
int main() {
    return run(3);
}
