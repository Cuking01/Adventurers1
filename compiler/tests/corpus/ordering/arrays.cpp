template <class T, unsigned I> struct Extent {
    static constexpr int value = 0;
};
template <class T, unsigned N, unsigned I> struct Extent<T[N], I> {
    static constexpr int value = Extent<T, I - 1>::value;
};
template <class T, unsigned N> struct Extent<T[N], 0> {
    static constexpr int value = N;
};
template <class T, unsigned I> struct Extent<T[], I> {
    static constexpr int value = Extent<T, I - 1>::value;
};
template <class T> struct Extent<T[], 0> {
    static constexpr int value = 0;
};
static_assert(Extent<char[2][4], 0>::value == 2);
static_assert(Extent<char[2][4], 1>::value == 4);
static_assert(Extent<char[][4], 0>::value == 0);
static_assert(Extent<char[][4], 1>::value == 4);
int main() {
    return Extent<int[3], 0>::value * 10 + Extent<char[2][4], 1>::value;
}
