int main() {
    auto unary = [](int n) static constexpr noexcept { return n * n; };
    auto scale = []<class T>(T x, T y) static { return x * y; };
    int (*pf)(int) = unary;
    return unary(3) + pf(4) + scale(3, 4) + int(scale(2.5, 4.0));
}
