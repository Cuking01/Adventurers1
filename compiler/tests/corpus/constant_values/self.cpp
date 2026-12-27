struct State {
    int steps;
    constexpr State next(int delta) const {
        auto result = *this;
        result.steps += delta;
        return result;
    }
    constexpr State saved() const { return *this; }
};

constexpr auto make(int n) {
    return State{n};
}
constexpr auto initial = make(2);
constexpr auto current = initial.next(3).saved();
static_assert(initial.steps == 2 && current.steps == 5);
int main() {
    return current.next(1).steps * 10 + initial.saved().steps;
}
