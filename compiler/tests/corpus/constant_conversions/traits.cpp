#include <type_traits>

constexpr auto exact = std::is_same<int, int>{};
static_assert(exact);
static_assert(!std::is_same<int, double>{});
static_assert(std::is_same<int, int>{} && !std::is_same<bool, int>{});
constexpr int rank = std::integral_constant<int, 3>{};
static_assert(rank + std::integral_constant<int, 4>{} == 7);

template <class T> constexpr int score() {
    if constexpr (std::is_same<T, int>{}) return 11;
    return 3;
}
int main() {
    return score<int>() * rank + score<double>();
}
