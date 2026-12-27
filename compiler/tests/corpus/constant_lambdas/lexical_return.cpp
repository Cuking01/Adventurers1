#include <type_traits>
constexpr auto test(int x) {
    return [=] { return std::is_same_v<decltype((x)), const int&>; };
}
constexpr auto c = test(3);
int main() {
    return c();
}
