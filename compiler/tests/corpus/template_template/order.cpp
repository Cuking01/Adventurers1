template <class T> struct Box {
    T n;
};
template <class T> struct Other {
    T n;
};

template <class T> constexpr int pick(T) {
    return 1;
}
template <template <class> class C, class T> constexpr int pick(C<T>) {
    return 2;
}
template <class T> constexpr int pick(Box<T>) {
    return 3;
}

template <class T> struct Kind {
    static constexpr int id = 1;
};
template <template <class> class C, class T> struct Kind<C<T>> {
    static constexpr int id = 2;
};
template <class T> struct Kind<Box<T>> {
    static constexpr int id = 3;
};

static_assert(pick(Box<int>{}) == Kind<Box<int>>::id);
static_assert(pick(Other<char>{}) == Kind<Other<char>>::id);
int main() {
    return pick(1) + 10 * pick(Other<int>{}) + 100 * pick(Box<int>{});
}
