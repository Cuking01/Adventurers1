struct Counter {
    int n;
    constexpr Counter& operator=(Counter rhs) {
        n = rhs.n * 2;
        return *this;
    }
};

constexpr int read() {
    Counter a{4}, b{1};
    Counter& result = (b = a);
    ++result.n;
    return b.n;
}
static_assert(read() == 9);
int main() {
    return read();
}
