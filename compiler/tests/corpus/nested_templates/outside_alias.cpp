namespace game {
struct Players {
    template <class T> struct State;
};
} // namespace game
using Roster = game::Players;
template <class U> struct Roster::State {
    U hp;
    static inline int hits = 0;
    int hit() { return ++hits + int(hp); }
};

template <class T> int sample(typename T::template State<int>& state) {
    return state.hit();
}
int main() {
    Roster::State<int> active{9};
    game::Players::State<int> backup{3};
    game::Players::State<double> spell{2.5};
    int first = sample<Roster>(active);
    int second = backup.hit();
    return first * 100 + second * 10 + spell.hit();
}
