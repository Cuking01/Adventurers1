#include <type_traits>
constexpr int solve(int x) {
    auto copied = [=] { return std::is_same_v<decltype((x)), const int&>; };
    auto alias = [&] { return std::is_same_v<decltype((x)), int&>; };
    auto name = [] { return std::is_same_v<decltype(x), int>; };
    return copied() * 100 + alias() * 10 + name();
}
constexpr int total = solve(5);
static_assert(total == 111);
int main() {
    return solve(3) + total;
}
