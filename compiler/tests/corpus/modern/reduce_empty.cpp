#include <array>
#include <functional>
#include <numeric>
#include <span>

constexpr int check() {
    std::span<const int> none;
    auto begin = none.begin();
    auto end = none.end();
    if (std::reduce(begin, end) != 0) return -1;
    if (std::reduce(begin, end, 5) != 5) return -2;
    if (std::reduce(begin, end, 9, std::multiplies<>{}) != 9) return -3;
    if (std::transform_reduce(begin, end, begin, 7) != 7) return -4;
    if (std::transform_reduce(begin, end, 4, std::plus<>{}, [](int x) { return x * x; }) != 4) return -5;
    if (std::transform_reduce(begin, end, begin, 8, std::plus<>{}, std::multiplies<>{}) != 8) return -6;
    std::array<int, 3> health{3, 1, 2};
    auto squared =
        std::transform_reduce(health.begin(), health.end(), 1, std::plus<>{}, [](int x) { return x * x; });
    return squared * 10 + std::reduce(health.begin(), health.end());
}
static_assert(check() == 156);
int main() {
    return check();
}
