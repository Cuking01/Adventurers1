struct State {
    int turn;
};

constexpr State tick(State& state) {
    ++state.turn;
    return state;
}
constexpr int simulate() {
    State state{0};
    tick(state);
    for (int i = 0; i < 2; tick(state))
        ++i;
    return state.turn;
}
static_assert(simulate() == 3);
int main() {
    return simulate();
}
