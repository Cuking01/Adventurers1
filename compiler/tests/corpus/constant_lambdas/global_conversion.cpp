auto scale = [](int x) { return x * 2; };
auto plus = [](auto x) { return x + 3; };
auto apply = [](int (*fn)(int), int x) { return fn(x); };
using Fn = int (*)(int);
constexpr Fn p = scale;
constexpr Fn q = plus;
static_assert(scale(5) == 10 && p(2) == 4);
static_assert(plus(3) == 6 && q(3) == 6);
static_assert(apply(plus, 4) == 7 && apply(scale, -1) == -2);
constexpr int next(int n) {
    return ::scale(n) + plus(n);
}
static_assert(next(8) == 27);
int main() {
    return p(7) + q(4) + next(6);
}
