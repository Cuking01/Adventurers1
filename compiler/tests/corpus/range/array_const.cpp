#include <type_traits>
int main() {
    const int a[] = {3, 5};
    auto& [x, y] = a;
    static_assert(std::is_same_v<decltype(x), const int>);
    auto [u, v] = a;
    static_assert(std::is_same_v<decltype(u), const int>);
    return x + y + u + v;
}
