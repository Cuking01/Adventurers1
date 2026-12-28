struct Gauge {
    int n;
    constexpr Gauge(int value) : n(value) {}
    constexpr Gauge(const Gauge& source) : n(source.n + 1) {}
    constexpr int read() {
        return [*this] { return n; }();
    }
};

constexpr int run() {
    Gauge g{3};
    auto first = [g] { return g.n; };
    auto second = first;
    return first() * 100 + second() * 10 + g.read();
}
static_assert(run() == 454);
int main() {
    return run();
}
