template <class T> struct Charge {
    int ticks;
};
template <> struct Charge<double> : Charge<int> {};
struct Bonus : Charge<int> {};
struct Effect : Bonus, Charge<double> {};

template <class T> int factor(const Charge<T>&) {
    return int(10 * T(2.5));
}

template <class T, class U> struct State {
    U value;
};
template <class U> struct State<double, U> : State<int, double> {};
template <class T> int score(const State<int, T>& state) {
    return int(10 * state.value);
}

int main() {
    Effect effect{};
    State<double, int> state{{4.5}};
    // Charge<double> hides Charge<int> even on the other path.
    // The directly supplied State<double,int> fails the fixed first argument.
    return 100 * factor(effect) + score(state);
}
