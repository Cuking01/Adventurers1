consteval int factor(int n) {
    int v = 1;
    for (int i = 1; i <= n; ++i) v *= i;
    return v;
}
constinit int total = factor(4);
int main() {
    constexpr int index = 2;
    constexpr int width = factor(index + 1);
    static_assert(width == 6);
    int xs[width] = {1, 2, 3};
    return ++total * 10 + xs[factor(2)];
}
