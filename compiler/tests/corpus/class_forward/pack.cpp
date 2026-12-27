template <class...> struct Team;
using Short = Team<int, char>;

template <class... Slots> struct Team {
    static constexpr int count = sizeof...(Slots);
    template <class Value> struct State;
    template <class V> struct State {
        V active;
    };
};

int main() {
    Short::State<int> slots{3};
    return slots.active + Short::count + Team<>::count;
}
