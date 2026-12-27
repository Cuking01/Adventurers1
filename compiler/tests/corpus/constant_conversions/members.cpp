struct Limit {
    int value;
    constexpr operator int() const { return value + 1; }
};
struct Budget {
    int low, high;
    constexpr Budget(int a, int b) : low(a), high(b) {}
};
struct Plan {
    int spent;
    constexpr Plan(Limit n) : spent(n) {}
};
constexpr Budget range{Limit{3}, Limit{6}};
constexpr Plan plan{Limit{4}};
static_assert(range.low == 4 && range.high == 7);
static_assert(plan.spent == 5);
int main() {
    return range.low * range.high - plan.spent;
}
