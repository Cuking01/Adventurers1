#include <tuple>
#include <type_traits>
int main() {
    int i = 1, j = 5;
    const auto& [a, b] = std::tie(i, j);
    static_assert(std::is_same_v<decltype(a), int&>);
    a = b * 2;
    auto [x, y] = std::tie(j, i);
    x += 1;
    y += 3;
    return 10 * i + j;
}
