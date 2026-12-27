struct Mana {
    int amount;
    constexpr int available() const { return amount; }
    constexpr auto snapshot() const {
        return [*this] { return available(); };
    }
    constexpr auto spend() {
        return [*this](int cost) mutable {
            amount -= cost;
            return this->available();
        };
    }
};
constexpr auto saved = Mana{24}.snapshot();
constexpr int run() {
    Mana pool{12};
    auto preview = pool.spend();
    int first = preview(3);
    auto copy = preview;
    int next = preview(1);
    return saved() + pool.amount + first + next + copy(5);
}
static_assert(run() == 57);
int main() {
    return run();
}
