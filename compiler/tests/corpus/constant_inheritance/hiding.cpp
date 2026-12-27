struct Base {
    int bonus;
    constexpr int score(int) const { return 20; }
    constexpr int score(double) const { return 5; }
};
struct Child : Base {
    using Base::score;
    constexpr int bonus() const { return Base::bonus + 1; }
    constexpr int score(int) const { return bonus() * 10; }
};
struct Team : Child {
    using Child::score;
    constexpr int score(bool active) const { return active ? bonus() : 0; }
};
constexpr int run() {
    Team c{{{3}}};
    return c.score(1) + c.score(1.0) + c.Base::score(0) + c.score(true);
}
static_assert(run() == 69);
int main() {
    return run();
}
