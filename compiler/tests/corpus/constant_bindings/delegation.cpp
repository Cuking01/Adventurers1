struct Price {
    int base;
    int tax;
    constexpr Price(int base, int tax) : base(base), tax(tax) {}
    constexpr Price(int n) : Price(n * 2, 1) { tax += 2; }
    constexpr Price() : Price(4) { ++base; }
};
constexpr int total() {
    auto [base, tax] = Price{};
    return base * 10 + tax;
}
static_assert(total() == 93);
int main() {
    return total();
}
