constexpr int score(int first, auto... rest) {
    return (first + ... + int(rest));
}
struct Apply {
    int operator()(auto f, auto&... args) const { return (0 + ... + f(args)); }
};
static_assert(score(3, 2, 1) == 6);
int main() {
    int a = 1, b = 3;
    return Apply{}([](int& x) { return ++x; }, a, b) + score(4, true, 2.4);
}
