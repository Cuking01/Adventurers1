#include <type_traits>
int main() {
    auto x = 3;
    constexpr bool same = std::is_same_v<decltype(x), int>;
    static_assert(same);
    return same;
}
