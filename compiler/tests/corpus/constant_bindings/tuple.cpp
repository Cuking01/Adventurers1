#include <tuple>
#include <type_traits>
constexpr int run(int speed) {
    std::tuple<int, double, int> actor(speed, 2.5, 3);
    auto& [s, delay, cost] = actor;
    auto [old, initial, base] = actor;
    s += 3;
    delay += 1;
    cost *= 2;
    const auto& [x, y, z] = actor;
    static_assert(std::is_same_v<decltype(old), int>);
    static_assert(std::is_same_v<decltype((delay)), double&>);
    static_assert(std::is_same_v<decltype(z), const int>);
    return 100 * x + 10 * int(y) + z + old + int(initial) + base;
}
static_assert(run(2) == 543);
int main() {
    return run(3);
}
