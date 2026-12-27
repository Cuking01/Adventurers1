struct Default {
    static constexpr int run(int n) { return n + 100; }
};
constexpr int real(int n) {
    return n * 3;
}
struct Custom : Default {
    int (*run)(int);
};
struct Team : Custom {};
constexpr int apply() {
    Team team{{{}, real}};
    auto rule = team.run;
    auto other = team.Default::run;
    return team.run(2) + rule(3) + other(1);
}
static_assert(apply() == 116);
int main() {
    return apply();
}
