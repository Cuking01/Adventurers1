struct Weight {
    int amount;
    constexpr Weight(int n, int scale = 3) : amount(n * scale) {}
    constexpr Weight(double n) : amount(int(n * 10)) {}
};
constexpr Weight make(int n) {
    return n;
}
constexpr int add(Weight a, const Weight& b) {
    return a.amount + b.amount;
}
constexpr Weight seed = 4;
constexpr int run() {
    Weight x = 1;
    const Weight& y = 2.5;
    return add(2, 3.5) + make(3).amount + x.amount + y.amount;
}
static_assert(seed.amount == 12);
static_assert(run() == 78);
int main() {
    return run() + seed.amount;
}
