template <class T> struct Policy {
    template <class U> static constexpr int score(U);
    static constexpr int (*fn)(int) = score<int>;
    static constexpr int cap = fn(4);
};
template <class X> template <class V> constexpr int Policy<X>::score(V n) {
    return n + 1;
}
static_assert(Policy<int>::cap == 5);
int main() {
    return Policy<int>::cap + Policy<int>::fn(6);
}
