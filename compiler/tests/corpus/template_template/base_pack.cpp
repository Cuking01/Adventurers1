template <int N> struct Limit {};
template <class... T> struct Actions {};
struct Loadout : Actions<int, double, int>, Limit<8> {};

template <class... T> constexpr int slots(const Actions<T...>&) {
    return sizeof...(T);
}
template <template <int> class Container, int Size> constexpr int capacity(const Container<Size>&) {
    return Size;
}
template <class T> struct Cell {
    T value;
};
struct A : Cell<int> {};
struct B : Cell<double> {};

template <class... T> int total(const Cell<T>&... cells) {
    return int(10 * (0 + ... + cells.value));
}

struct Team : Actions<char> {};
template <class A0, class... T> int after(const Actions<T...>&, A0 initial) {
    return initial + sizeof...(T);
}

int main() {
    constexpr Loadout pack{};
    static_assert(slots(pack) == 3 && capacity(pack) == 8);
    A first{{7}};
    B next{{1.5}};
    return 100 * after(Team{}, slots(pack)) + total(first, next);
}
