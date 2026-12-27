struct Health {
    int base;
    constexpr int score(int hp) const { return base + hp; }
};
struct Mana {
    int base;
    constexpr int score(double mp) const { return base + int(mp * 2); }
};
struct Rating : Health, Mana {
    using Health::score, Mana::score;
    constexpr int score(bool active) const { return active ? 7 : 3; }
    constexpr int total() const { return score(3) * 100 + score(2.5) * 10 + score(false); }
};
constexpr Rating standard{{1}, {2}};
constexpr int run(Rating r) {
    r.Mana::base += 1;
    return r.total() + r.score(4.0);
}
static_assert(standard.total() == 473);
static_assert(run(standard) == 494);
int main() {
    return run(standard);
}
