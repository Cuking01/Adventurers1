int live;
int created;
template <class T> struct Box {
    T value;
    Box(T n) : value(n) {
        ++live;
        ++created;
    }
    Box(const Box&) = delete;
    Box(Box&&) = delete;
    ~Box() { --live; }
};

template <class F> auto make(F f) {
    using R = decltype(f());
    return Box<R>(f());
}

template <class F> auto make_two(F f) {
    using R = decltype(f());
    Box<R> a = Box<decltype(f())>{f()};
    return Box<R>(a.value + f());
}

int main() {
    auto f = [] { return 5; };
    auto x = make(f);
    auto y = make_two(f);
    return x.value + y.value + 100 * created + live * 1000;
}
