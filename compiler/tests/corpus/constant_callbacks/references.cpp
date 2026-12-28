using Op = int(int);
constexpr int twice(int x) {
    return 2 * x;
}
constexpr int inc(int x) {
    return x + 1;
}
constexpr int run(Op& fn, int x) {
    return fn(x);
}
constexpr bool same(Op& a, Op& b) {
    return a == b && &a == &b;
}
constexpr Op& choose(bool boost) {
    return boost ? twice : inc;
}
constexpr int test() {
    Op& a = inc;
    auto& b = twice;
    auto* p = inc;
    auto f = choose(true);
    return run(a, 5) + run(b, 7) + f(p(3)) + run(*p, 1);
}
static_assert(same(inc, inc));
static_assert(&choose(false) == &inc && choose(true)(3) == 6);
static_assert(test() == 30);
int main() {
    return same(twice, inc) ? -1 : test() + run(twice, 2);
}
