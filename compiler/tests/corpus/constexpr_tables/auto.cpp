struct Cost {
    int amount;
    int bonus;
    constexpr int total() const { return amount + bonus; }
};
constexpr auto step = Cost{3, 7};
static_assert(step.total() == 10);
int main() {
    constexpr auto next = Cost{8, step.amount};
    static_assert(next.total() == 11);
    return step.total() + next.total();
}
