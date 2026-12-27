struct State {
    int n;
    int* current;
    constexpr State(const State& other) : n(other.n), current(other.current) {}
    constexpr explicit State(int x) : n(x), current(&n) {}
};
struct Team {
    int pad;
    State s;
};
constexpr State make(int x) {
    return State(x);
}
constexpr Team setup(int x) {
    return Team{4, make(x)};
}
constexpr int run() {
    Team t = setup(7);
    *t.s.current += 4;
    return t.s.n;
}
static_assert(run() == 11);
int main() {
    return run();
}
