struct State {
    int hp, mp;
};
template <auto Field> int get(const State& s) {
    return s.*Field;
}
template <int State::*Field> struct Column {
    int operator()(const State* s) const { return Field == nullptr ? -1 : s->*Field; }
};
template <class C, class T, T C::*M> struct Project {
    static constexpr T read(const C& object) { return object.*M; }
};
static_assert(Project<State, int, &State::hp>::read(State{8, 4}) == 8);
int main() {
    State s{5, 6};
    Column<&State::hp> hp;
    Column<&State::mp> mp;
    Column<nullptr> absent;
    return get<&State::mp>(s) + hp(&s) * 10 + mp(&s) + absent(&s);
}
