#include <type_traits>
template <class T> constexpr int test(T v) {
    return std::is_same_v<decltype(v), int> ? 9 : 0;
}
static_assert(test(4) == 9);
int main() {
    return test(7);
}
