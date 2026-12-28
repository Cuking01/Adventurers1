template <class T> struct Policy {
    template <class U> static constexpr auto score(U);
    static constexpr auto cap = score(T{4});
};
template <class X> template <class V> constexpr auto Policy<X>::score(V n) {
    return n + 2;
}
int main() {
    return Policy<int>::cap;
}
