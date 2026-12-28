struct Points {
    int n;
    constexpr Points(int x) : n(x) {}
    template <class T> explicit constexpr Points(T& source) : n(source.n + 10) {}
};

constexpr int score(Points points) {
    return points.n;
}
constexpr int run() {
    Points x{2};
    Points direct(x);
    Points list{x};
    Points copy = x;
    auto read = [x] { return x.n; };
    auto init = [saved = x] { return saved.n; };
    return direct.n + list.n + copy.n + read() + init() + score(x);
}
static_assert(run() == 42);
int main() {
    return run();
}
