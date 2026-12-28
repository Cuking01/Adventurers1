#include <concepts>
struct Unit {
    int hp, rank;
};
struct Less {
    constexpr bool operator()(const Unit& x, const Unit& y) const { return x.rank < y.rank; }
};
struct Equal {
    bool operator()(const Unit& a, const Unit& b) const { return a.rank == b.rank; }
};
struct Disabled {
    void operator()(const Unit&) const;
};
struct Explicit {
    explicit operator bool() const;
};
struct Test {
    Explicit operator()(const Unit&) const;
};
struct Alive {
    constexpr int operator()(const Unit& x) const { return x.hp; }
};
static_assert(std::predicate<Alive, const Unit&> && !std::predicate<Alive, int>);
static_assert(!std::predicate<Test, Unit> && !std::predicate<Disabled, Unit>);
static_assert(std::relation<Less, Unit, Unit> && !std::relation<Less, Unit, int>);
static_assert(std::strict_weak_order<Less, const Unit&, Unit&>);
static_assert(std::equivalence_relation<Equal, Unit, Unit>);
template <std::predicate<const Unit&> Pred, std::strict_weak_order<Unit, Unit> Compare>
constexpr int select(const Unit (&units)[3], Pred live, Compare less) {
    int best = -1;
    for (int i = 0; i < 3; ++i)
        if (live(units[i]) && (best < 0 || less(units[best], units[i]))) best = i;
    return best;
}
int main() {
    Unit team[3]{{1, 2}, {0, 8}, {3, 5}};
    return select(team, Alive{}, Less{});
}
