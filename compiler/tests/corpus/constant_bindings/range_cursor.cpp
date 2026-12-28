struct Row {
    int n, value;
};
struct Counter {
    int n;
    constexpr Row operator*() const { return {n, n * n}; }
    constexpr void operator++() { ++n; }
    constexpr bool operator!=(const Counter& other) const { return n != other.n; }
};
struct Span {
    Counter first, last;
    constexpr Counter& begin() { return first; }
    constexpr Counter& end() { return last; }
};
constexpr int sum(int n) {
    Span span{{1}, {n}};
    int acc = 0;
    for (auto [i, v] : span)
        acc += i + v;
    return acc * 10 + span.first.n;
}
static_assert(sum(4) == 201);
int main() {
    return sum(6);
}
