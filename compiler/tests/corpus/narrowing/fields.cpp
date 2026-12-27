struct Amount {
    int raw;
    constexpr Amount(int n) : raw(n) {}
    constexpr Amount(double n) : raw(static_cast<int>(n * 10)) {}
};
struct Cost {
    unsigned energy;
    double mana;
    bool available;
    Amount amount;
};
constexpr Cost initial{8, 16, 1, Amount{1.5}};
int main() {
    int base = 4;
    unsigned limit{static_cast<unsigned>(base)};
    double scaled{double(base)};
    bool canPay{bool(base)};
    int charge(1.75);
    Cost current{limit, scaled, canPay, Amount{charge}};
    return int(current.mana + initial.mana) + int(initial.energy + current.energy) + current.amount.raw +
           initial.amount.raw + (canPay && initial.available);
}
