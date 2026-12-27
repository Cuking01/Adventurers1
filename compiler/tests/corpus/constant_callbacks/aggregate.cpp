struct Skill {
    static constexpr int cast(int n) { return n + 3; }
    static constexpr int boost(int n) { return n * 3; }
    constexpr int cost(int n) const { return n - 1; }
};
struct Action {
    int (*invoke)(int);
    int (Skill::*mp)(int) const;
    int n;
    constexpr int apply(Skill hero) const { return (hero.*mp)(invoke(n)); }
};
constexpr Action skills[] = {{&Skill::cast, &Skill::cost, 1}, {Skill::boost, &Skill::cost, 2}};
static_assert(skills[1].apply(Skill{}) == 5);
int main() {
    return skills[0].apply(Skill{}) * 10 + skills[1].apply(Skill{});
}
