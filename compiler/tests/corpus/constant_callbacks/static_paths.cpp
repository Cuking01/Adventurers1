struct Base {
    static constexpr int score(int level) { return level * 2; }
};
struct A : Base {};
struct B : Base {};
struct Team : A, B {};
struct Custom : A {
    static constexpr int score(int level) { return level + 4; }
};
constexpr auto twice = Team{}.score;
constexpr auto extra = &Custom{}.score;
constexpr int run() {
    const Team team{};
    auto p = &team;
    auto step = &p->score;
    auto base = Custom{}.Base::score;
    return step == base && twice == base ? extra(base(5)) : 0;
}
static_assert(run() == 14);
int main() {
    return run() + twice(4);
}
