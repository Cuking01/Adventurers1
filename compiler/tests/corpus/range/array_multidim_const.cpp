#include <type_traits>
int main() {
    const int positions[2][2] = {{1, 2}, {3, 4}};
    auto&& [left, right] = positions;
    auto [front, back] = positions;
    const auto& [x, y] = left;
    static_assert(std::is_same_v<decltype((front[0])), const int&>);
    static_assert(std::is_same_v<decltype(y), const int>);
    static_assert(std::is_same_v<decltype((right[0])), const int&>);
    return x + y + front[0] + back[1];
}
