#include <concepts>
struct Unit {
    int score;
};
int main() {
    auto plus = [](std::integral auto x) { return x + 1; };
    auto twice = []<std::integral T>(T x) { return x * 2; };
    auto extra = []<class T>
        requires std::integral<T>
    (T x) { return x + 2; };
    auto rank = [](auto& v) -> int
        requires requires { v.score; }
    { return v.score; };
    static_assert(std::invocable<decltype(plus), int> && !std::invocable<decltype(plus), double>);
    static_assert(std::invocable<decltype(twice), unsigned> && !std::invocable<decltype(twice), Unit>);
    static_assert(std::invocable<decltype(extra), int> && !std::invocable<decltype(extra), double>);
    static_assert(std::invocable<decltype(rank), Unit&> && !std::invocable<decltype(rank), int&>);
    Unit p{6};
    return plus(3) + twice(4) + extra(7) + rank(p);
}
