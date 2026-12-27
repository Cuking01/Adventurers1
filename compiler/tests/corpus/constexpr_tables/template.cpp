template <typename T>
constexpr T twice(T x) {
    return x + x;
}

template <int N>
constexpr int powers(int seed) {
    int table[N] = {};
    table[0] = seed;
    for (int i = 1; i < N; ++i)
        table[i] = twice(table[i - 1]);
    return table[N - 1];
}

static_assert(twice(1.5) == 3.0);
constexpr int score = powers<5>(3);
static_assert(score == 48 && powers<3>(2) == 8);

int main() {
    return score + powers<4>(2) + twice<int>(7);
}
