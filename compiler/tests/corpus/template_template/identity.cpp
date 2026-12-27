template <class T> struct Box {
    T value;
};
template <class T> using Alias = Box<T*>;

template <template <class> class C> struct Tag {
    static constexpr int rank = 2;
};
template <> struct Tag<Alias> {
    static constexpr int rank = 5;
};

template <template <class> class C, class T> struct Score {
    static constexpr int rank = 3;
};
template <class T> struct Score<Box, T> {
    static constexpr int rank = 8;
};
template <template <class> class C> constexpr int pick() {
    return 1;
}
template <> constexpr int pick<Box>() {
    return 4;
}

static_assert(Tag<Alias>::rank != Tag<Box>::rank);
int main() {
    return Tag<Box>::rank + Tag<Alias>::rank + Score<Box, int>::rank + Score<Alias, int>::rank + pick<Box>();
}
