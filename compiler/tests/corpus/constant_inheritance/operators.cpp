struct Indexed {
    int n;
    constexpr int operator[](int x) const { return n + x; }
    constexpr int operator+(int x) const { return n + 2 * x; }
};
struct Weighted {
    int n;
    constexpr int operator[](double x) const { return n + int(x); }
    constexpr int operator+(double x) const { return n + int(3 * x); }
};
struct Scores : Indexed, Weighted {
    using Indexed::operator[], Weighted::operator[];
    using Indexed::operator+, Weighted::operator+;
};
constexpr int run() {
    const Scores x{{3}, {5}};
    return x[1] + x[1.0] + (x + 3) + (x + 2.0);
}

static_assert(run() == 30);
int main() {
    return run();
}
