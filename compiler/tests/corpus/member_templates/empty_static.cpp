struct Party {
    static constexpr int rank(int mana) { return 10 + mana; }
    template <class T = int> static constexpr int rank(T mana) { return 2 * mana; }
};
constexpr auto fromParty = Party{}.rank<>;
constexpr auto fromType = &Party::rank<>;
constexpr int evaluate() {
    Party party{};
    auto p = &party;
    auto rate = &p->rank<>;
    return rate(3) + party.rank(3) + Party::rank<>(3) + fromParty(1);
}
static_assert(fromType(2) == 4 && evaluate() == 27);
int main() {
    return evaluate() + fromType(3);
}
