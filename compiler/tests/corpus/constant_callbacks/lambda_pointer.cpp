using Rule = int (*)(int);
constexpr Rule step = [](int x) { return x + 2; };
constexpr auto doubled = +[](int x) { return 2 * x; };
constexpr int apply(Rule rule, int n) {
    return rule(n);
}
static_assert(apply(step, 3) == 5 && doubled(4) == 8);
static_assert(apply([](int n) { return n - 1; }, 9) == 8);
int main() {
    auto raised = +[](int n) { return n + 5; };
    return doubled(raised(step(3)));
}
