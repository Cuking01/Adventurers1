class Charge {
    int amount;

  public:
    constexpr Charge(int n) : amount(n) {}
    constexpr Charge boosted(int extra) const { return Charge{amount + extra}; }
    constexpr int value() const { return amount; }
};
struct Shot {
    Charge cost;
    constexpr Shot(Charge c) : cost(c) {}
};

constexpr Shot make(int n) {
    Charge base{n};
    return Shot{base.boosted(2)};
}
constexpr auto draft = make(4);
static_assert(draft.cost.value() == 6);
static_assert(make(1).cost.boosted(3).value() == 6);
int main() {
    return draft.cost.value() * 10 + make(5).cost.value();
}
