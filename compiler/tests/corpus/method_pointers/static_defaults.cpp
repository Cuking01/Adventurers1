struct Amount {
    int value;
    static constexpr int get(const Amount* p, int factor = 5) { return p->value * factor; }
    constexpr int get(int extra = 2) const { return value + extra; }
};
constexpr int test() {
    Amount amount{3};
    return Amount::get(&amount) + amount.get() + amount.get(&amount, 4) + amount.get(2);
}
static_assert(test() == 37);
int main() {
    return test();
}
