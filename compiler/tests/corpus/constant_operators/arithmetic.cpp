struct Cost {
    int n;
    constexpr Cost& operator+=(const Cost& other) {
        n += other.n;
        return *this;
    }
    constexpr Cost operator-() const { return Cost{-n}; }
};
constexpr Cost operator+(Cost a, const Cost& b) {
    a += b;
    return a;
}
constexpr int run() {
    Cost a{4}, b{2};
    Cost& first = a += b;
    first.n += 1;
    return (a + -b).n * 10 + a.n;
}
static_assert(run() == 57);
int main() {
    return run();
}
