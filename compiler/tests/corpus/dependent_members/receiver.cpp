template <class T> struct Policy {
    template <class U> int score(U) &;
    template <class U> int score(U) const&;
};
template <class X> template <class V> int Policy<X>::score(V points) const& {
    return points + 1;
}

template <class X> template <class V> int Policy<X>::score(V points) & {
    return points * 2;
}

int main() {
    Policy<int> a;
    const Policy<int> c{};
    return a.score(3) + c.score(4);
}
