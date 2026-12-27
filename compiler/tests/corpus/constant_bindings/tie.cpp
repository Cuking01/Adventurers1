#include <tuple>
#include <type_traits>
constexpr int run(int energy) {
    int cost = 4;
    const auto& [a, b] = std::tie(energy, cost);
    static_assert(std::is_same_v<decltype(a), int&>);
    a -= b;
    auto aliases = std::tie(cost, energy);
    auto [x, y] = aliases;
    x += 1;
    y += std::get<0>(aliases);
    return 10 * energy + cost;
}
static_assert(run(8) == 95);
int main() {
    return run(10);
}
