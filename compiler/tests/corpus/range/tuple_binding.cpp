#include <tuple>
#include <type_traits>
int main() {
    std::tuple<int, double, int> values(3, 5.5, 7);
    auto& [first, middle, last] = values;
    auto [a, b, c] = values;
    first += 4;
    middle += 0.5;
    last += 10;
    const auto& [x, y, z] = values;
    static_assert(std::is_same_v<decltype(first), int>);
    static_assert(std::is_same_v<decltype((middle)), double&>);
    static_assert(std::is_same_v<decltype(x), const int>);
    static_assert(std::is_same_v<decltype((y)), const double&>);
    return a + int(2 * b) + c + 10 * x + int(y) + z;
}
