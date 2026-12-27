template <class T> struct Slot;
template <template <class> class Cell, class T> struct Counter;
template <template <class> typename Storage, class Value> struct Counter {
    Storage<Value> state;
    constexpr Value gain(Value amount) { return state.value += amount; }
};
using Health = Counter<Slot, int>;
template <class T> struct Slot {
    T value;
};

constexpr int simulate() {
    Health hp{{7}};
    int before = hp.state.value;
    return before * 10 + hp.gain(2);
}
static_assert(simulate() == 79);
int main() {
    return simulate();
}
