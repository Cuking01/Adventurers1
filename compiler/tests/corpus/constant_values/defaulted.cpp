struct Counter {
    int n;
    constexpr Counter(int seed) : n(seed) {}
    constexpr Counter(const Counter&) = default;
    constexpr Counter& operator=(const Counter&) = default;
};

constexpr Counter adjust(Counter current) {
    Counter previous{current};
    ++current.n;
    previous = current;
    ++current.n;
    return previous;
}
constexpr Counter base{6};
constexpr auto saved = adjust(base);
static_assert(saved.n == 7 && base.n == 6);
int main() {
    return adjust(saved).n * 10 + base.n;
}
