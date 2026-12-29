struct Base {
    unsigned a : 5;
    unsigned b : 6;
    constexpr Base(unsigned a, unsigned b) : a(a), b(b) {}
    constexpr unsigned sum() const { return a + b; }
};
struct Pair : Base {
    constexpr Pair(unsigned a, unsigned b) : Base(a, b) {}
    unsigned : 4;
    unsigned c : 7 = 45;
    constexpr int value() const { return sum() + c; }
};
union Choice {
    unsigned a : 7;
    int b : 5;
    int x;
};
constexpr int compute() {
    Choice v{.a = 3};
    v.b = -3;
    auto u = v;
    v.x = 42;
    Pair p(4, 8);
    return p.value() + v.x + u.b;
}
static_assert(compute() == 96);
int main() {
    Pair p(1, 7);
    const unsigned& old = p.b;
    p.b += 10;
    return compute() + old + p.sum();
}
