template <class T> struct Fixed {
    static constexpr int cells = -1;
};
template <class T, unsigned N> struct Fixed<T[N]> {
    static constexpr int cells = N;
};
template <class T> struct Open {
    static constexpr bool value = false;
};
template <class T> struct Open<T[]> {
    static constexpr bool value = true;
};
static_assert(Fixed<int[]>::cells == -1);
static_assert(!Open<int[3]>::value);
static_assert(Open<int*[]>::value);
static_assert(!Open<int (*)[]>::value);
static_assert(Fixed<int[3]>::cells == 3);
int main() {
    return Fixed<int[20]>::cells + (Open<char[]>::value ? 100 : 0);
}
