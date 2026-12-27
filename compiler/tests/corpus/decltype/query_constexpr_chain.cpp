#include <type_traits>
auto first = 8;
constexpr bool ready = std::is_same_v<decltype(first), int>;
constexpr int cost = ready ? 3 : 6;
static_assert(ready && cost == 3);
int main() {
    auto v = first + 1;
    constexpr auto a = std::is_same_v<decltype(v), int>;
    constexpr bool b = a && ready;
    static_assert(b);
    return b ? cost : -1;
}
