struct Score {
    int n;
    constexpr int operator()(int k) & { return n + k; }
    constexpr int operator()(int k) && { return n * k; }
    constexpr int operator[](int k) const& { return n - k; }
    constexpr int operator[](int k) const&& { return n + k; }
    constexpr int operator-() const& { return -n; }
    constexpr int operator-() && { return -2 * n; }
    constexpr int operator=(int k) & {
        n = k;
        return n;
    }
    constexpr int operator=(int k) && { return k + 9; }
};

constexpr int score() {
    Score s{3};
    int a = s(4) + Score{3}(4) + s[2] + Score{3}[2];
    int b = -s + -Score{3};
    int c = (s = 7);
    return a + b + c + (Score{} = 4) + s.n;
}

static_assert(score() == 43);
int main() {
    return score();
}
