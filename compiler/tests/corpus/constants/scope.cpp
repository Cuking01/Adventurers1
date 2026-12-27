const int base = 3;
constexpr double factor = base;

constexpr int price(int quantity, int unit = base);
constexpr int price(int quantity, int unit) {
    return quantity * unit;
}

int surcharge() { return 11; }
constexpr int cost(int base, bool rush) {
    int x = price(base);
    int y = x++;
    return y + x + (rush ? surcharge() : 0);
}

constexpr int normal = cost(4, false);
static_assert(factor / 2 == 1.5);
static_assert(normal == 25);

int main() {
    return cost(5, true) - normal;
}
