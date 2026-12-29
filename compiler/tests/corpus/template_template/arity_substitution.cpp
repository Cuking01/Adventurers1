template<class...> using Nothing = void;
template<class T> struct Single {};
template<class T, class U> struct Pair {};
template<class T> using Item = Single<T>;
template<class T, class U> using Entry = Pair<T, U>;

template<template<class...> class C, class T, class = void> struct Width {
    static constexpr int value = 0;
};
template<template<class...> class C, class T> struct Width<C, T, Nothing<C<T>>> {
    static constexpr int value = 1;
};
template<template<class...> class C, class T, class = void> struct PairWidth {
    static constexpr int value = 0;
};
template<template<class...> class C, class T> struct PairWidth<C, T, Nothing<C<T, T>>> {
    static constexpr int value = 2;
};

static_assert(Width<Single, int>::value == 1);
static_assert(Width<Pair, int>::value == 0);
static_assert(PairWidth<Single, int>::value == 0);
static_assert(PairWidth<Pair, int>::value == 2);
static_assert(Width<Entry, int>::value == 0);
static_assert(PairWidth<Item, int>::value == 0);
int main() {
    return 40 * Width<Item, int>::value + PairWidth<Entry, int>::value;
}
