struct Cost {
    int n;
    constexpr operator int() const { return n; }
};

constexpr int charge(int points) {
    return 2 * points;
}
constexpr int charge(double points) {
    return -1;
}
constexpr int spend(Cost cost) {
    return charge(cost);
}
constexpr int listed(int base, int add = Cost{3}) {
    return base + add;
}
static_assert(spend(Cost{7}) == 14);
static_assert(listed(Cost{2}) == 5);
int main() {
    return spend(Cost{6}) + listed(3);
}
