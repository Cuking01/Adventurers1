struct State {
    State* owner;
    int n;
    constexpr State(const State& other) : owner(other.owner), n(other.n) {}
    constexpr explicit State(int x) : owner(this), n(x) {}
};
constexpr State make(int x) {
    return State(x);
}
constexpr int run() {
    State s = make(12);
    return s.owner == &s ? s.owner->n : 1;
}
static_assert(run() == 12);
int main() {
    return run();
}
