#include <array>
#include <type_traits>
struct Hit {
    int damage;
    int count;
};
constexpr int run(int v) {
    const int limits[] = {3, 7};
    auto [a, b] = limits;
    auto& [x, y] = limits;
    static_assert(std::is_same_v<decltype(a), const int>);
    static_assert(std::is_same_v<decltype((y)), const int&>);
    const Hit hit{v, 2};
    auto [damage, count] = hit;
    const auto& [base, times] = hit;
    static_assert(std::is_same_v<decltype(damage), int>);
    static_assert(std::is_same_v<decltype(base), const int>);
    damage += b;
    return (base + damage) * count + a + x + y + times;
}
static_assert(run(4) == 45);
int main() {
    return run(5);
}
