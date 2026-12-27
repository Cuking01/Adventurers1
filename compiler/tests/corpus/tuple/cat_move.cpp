#include <array>
#include <tuple>

struct Charge {
    int amount;
    explicit Charge(int n) : amount(n) {}
    Charge(const Charge&) = delete;
    Charge(Charge&& other) : amount(other.amount) { other.amount = 0; }
};

int main() {
    std::array<Charge, 2> slots{Charge(2), Charge(5)};
    std::tuple<Charge> reserve(Charge(3));
    auto charges = std::tuple_cat(std::move(slots), std::pair{1, 2}, std::move(reserve));
    if (slots[0].amount || slots[1].amount || std::get<0>(reserve).amount) return -1;
    return std::apply(
        [](Charge a, Charge b, int x, int y, Charge c) { return a.amount * x + b.amount * y + c.amount; },
        std::move(charges));
}
