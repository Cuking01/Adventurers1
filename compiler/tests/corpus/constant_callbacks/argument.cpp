using Rule = int (*)(int);
constexpr int count(int n) {
    return n + 7;
}
constexpr int count2(int n) {
    return n + 1;
}
constexpr int run(Rule f, int value) {
    auto twice = [f](int x) { return f(f(x)); };
    return twice(value);
}
static_assert(run(count, 1) == 15);
int main() {
    return run(&count2, 39) + run(count, 1);
}
