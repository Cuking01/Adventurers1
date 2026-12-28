#include <concepts>
template <class T>
concept Whole = std::integral<T> && !std::same_as<T, bool>;
template <Whole T>
    requires(std::same_as<T, int> || std::same_as<T, unsigned>)
constexpr int hit(T a, std::integral auto b)
    requires(sizeof(a) == sizeof(b))
{
    return int(a + b);
}
template <class T> constexpr int hit(T, auto) {
    return 0;
}
template <class... T>
concept CanSum = requires(T... v) { (0 + ... + v); };
template <std::integral... T> constexpr int sum(T... v) {
    return (0 + ... + v);
}
template <class... T>
concept Allowed = requires(T... v) { sum(v...); };
static_assert(Allowed<int> && !Allowed<double> && Allowed<> && Allowed<unsigned, int>);
static_assert(CanSum<> && CanSum<int, double>);
static_assert(hit(true, 2) == 0 && hit(2, 3) == 5 && hit(2, 0.5) == 0);
int main() {
    auto add = [](std::integral auto... n) { return (0 + ... + n); };
    return hit(1u, 4) + add(1, 2, 3) + add();
}
