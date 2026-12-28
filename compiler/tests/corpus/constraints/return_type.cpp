#include <concepts>

constexpr std::integral auto adjust(int n);
constexpr std::integral auto adjust(int n) {
    return n + 1;
}
template <class T> constexpr std::same_as<T> auto read(T value) {
    return value;
}
constexpr auto scale(std::integral auto n) -> std::integral auto {
    return n * 3;
}
constexpr auto triple = []<class T>(T x) -> std::same_as<T> auto { return scale(x); };
constexpr auto combine = [](int x, int y) -> std::integral auto { return x + y; };
static_assert(combine(triple(3), read(4)) == 13);
static_assert(adjust(4) == 5);

int points = 4;
std::same_as<int&> decltype(auto) current() {
    return (points);
}
std::integral auto& target() {
    return points;
}
int main() {
    current() = combine(read(3), adjust(6));
    return triple(target());
}
