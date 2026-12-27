#include <type_traits>
template <class T, typename std::enable_if<std::is_integral_v<T>, int>::type = 0> constexpr int count(T n) {
    return n + 1;
}
constexpr int count(double n) {
    return int(n * 10);
}
static_assert(count(2) == 3);
static_assert(count(2.0) == 20);
int main() {
    return count(4) + count(0.75);
}
