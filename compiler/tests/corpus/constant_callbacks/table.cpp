using Op = int (*)(int);
constexpr int plus(int n) {
    return n + 1;
}
constexpr int twice(int n) {
    return 2 * n;
}
constexpr double twice(double n) {
    return 4 * n;
}
constexpr Op ops[] = {plus, &twice, nullptr};
constexpr int score(int v) {
    int total = 0;
    for (int i = 0; i < 2; ++i)
        total += ops[i](v);
    return total;
}
static_assert(score(3) == 10);
int main() {
    return ops[2] ? 0 : score(9);
}
