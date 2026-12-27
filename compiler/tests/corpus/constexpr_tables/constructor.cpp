class Counter {
    int value;
    int step = 2;

public:
    constexpr Counter(int initial) : value(initial) {}
    constexpr Counter(int initial, int step) : value(initial), step(step) {}
    constexpr void advance() { this->value += step; }
    constexpr int read() const { return value; }
    constexpr int next() const { return read() + step; }
};

constexpr Counter start{8};
constexpr int test(int count) {
    Counter other(start.next(), 3);
    for (int i = 0; i < count; ++i)
        other.advance();
    return other.read();
}

static_assert(start.read() == 8 && test(4) == 22);
static_assert(Counter{5}.next() == 7);
int main() {
    return test(4) + start.next();
}
