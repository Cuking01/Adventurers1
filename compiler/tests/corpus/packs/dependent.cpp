template <class T, T... V> struct Sequence {
    static int sum() { return (0 + ... + V); }
};
template <class T, T N> constexpr T add(T x) {
    return x + N;
}
template <class T, T V> struct Item {
    static constexpr T value = V;
};
template <> struct Item<unsigned, 7> {
    static constexpr unsigned value = 19;
};
static_assert(Item<unsigned, 7U>::value == 19);
static_assert(Item<int, 7>::value == 7);
int main() {
    return Sequence<int, 4, 7, 3>::sum() + add<int, 7>(1);
}
