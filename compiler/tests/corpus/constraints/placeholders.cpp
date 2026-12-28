#include <concepts>

template <std::integral I> struct Score {
    I value;
};
template <std::integral T> constexpr int pick(T) {
    return 1;
}
template <std::signed_integral T> constexpr int pick(T) {
    return 2;
}
template <class T> constexpr int pick(T) {
    return 3;
}
template <std::same_as<int> T> constexpr T id(T x) {
    return x;
}
template <std::integral... T> constexpr int sum(T... x) {
    return (0 + ... + x);
}
template <std::integral auto N> constexpr int cost = N + 1;
template <std::integral T>
    requires(sizeof(T) > 0)
constexpr auto duplicated(T x) {
    return x + x;
}
static_assert(cost<3> == 4 && cost<2u> == 3);
static_assert(sum() == 0 && sum(1u, 2, 3) == 6);
static_assert(pick(4) == 2 && pick(1u) == 1 && pick(3.5) == 3);
int main() {
    Score<int> p{4};
    return duplicated(id(p.value)) + pick(p.value);
}
