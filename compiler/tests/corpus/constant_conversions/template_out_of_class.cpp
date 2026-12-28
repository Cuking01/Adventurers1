struct Key {
    int rank;
    template <class T> explicit constexpr operator T() const;
};
template <class R> constexpr Key::operator R() const {
    return R(rank + 3);
}
template <class P> struct Scale {
    P factor;
    template <class T> constexpr operator T() const;
};
template <class X> template <class Y> constexpr Scale<X>::operator Y() const {
    return Y(factor * 2);
}
constexpr int run() {
    Key key{5};
    Scale<int> x{4};
    int y = x;
    return key ? y + static_cast<int>(key) + int(x.operator double()) : 1;
}
static_assert(run() == 24);
int main() {
    return run();
}
