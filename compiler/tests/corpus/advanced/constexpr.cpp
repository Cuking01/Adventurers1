constexpr int factorial(int n) {
    int value = 1;
    for (int i = 2; i <= n; ++i) value *= i;
    return value;
}

static_assert(factorial(5) == 120);

template <int N>
int fold(int v) {
    if constexpr (N == 0) return v;
    else return fold<N - 1>(v * N);
}

int main() {
    int hp[factorial(3)] = {1, 2, 3, 4, 5, 6};
    return fold<4>(hp[factorial(3) - 1]);
}
