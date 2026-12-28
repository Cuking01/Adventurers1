struct Weight {
    int n;
    constexpr Weight(int x) : n(x) {}
    template <class T> constexpr Weight(T& source, int factor = 3) : n(source.n * factor) {}
    template <class T> constexpr Weight(const T& source) : n(source.n + 42) {}
};

constexpr int run() {
    Weight a{4};
    Weight b = a;
    const Weight& c = a;
    Weight d = c;
    return b.n + d.n;
}

static_assert(run() == 16);
int main() {
    return run();
}
