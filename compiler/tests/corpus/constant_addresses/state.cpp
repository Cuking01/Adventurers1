struct State {
    int front[2];
    int back[2];
};
State state{{1, 2}, {3, 4}};
constexpr int& at(State& s, int i) {
    return s.back[i];
}
constexpr auto next = &at(state, 1);
constexpr int* const* ref = &next;
static_assert(next == &state.back[1]);
static_assert(state.front != &state.back[0] && *ref == next);
int main() {
    **ref *= 3;
    *state.front += state.back[1];
    return state.front[0];
}
