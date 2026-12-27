struct Numeric {
    template <class T> constexpr int score(T x) const { return int(x * 10); }
};
struct Final : Numeric {
    using Numeric::score;
    constexpr int score(int x) const { return x + 5; }
};
constexpr int run() {
    Final s{};
    return s.score(5) + s.score(0.5) + s.score<int>(3);
}

static_assert(run() == 45);
int main() {
    return run();
}
