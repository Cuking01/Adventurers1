int dead(int x) {
    return x + 1;
}
struct Stats {
    int hp, mp;
    constexpr int score(int n) const { return hp * n + mp; }
    constexpr int spend(int k) { return mp -= k; }
};
using F = int (Stats::*)(int) const;
constexpr auto get = &Stats::score;
constexpr F pc = get;
constexpr int evaluate() {
    Stats s{2, 9};
    constexpr auto pay = &Stats::spend;
    (s.*pay)(3);
    return ((&s)->*get)(5);
}
static_assert(evaluate() == 16);
static_assert(get == pc);
constexpr Stats s{3, 7};
static_assert((s.*pc)(4) == 19);
int main() {
    return evaluate() * 10 + (s.*get)(3);
}
