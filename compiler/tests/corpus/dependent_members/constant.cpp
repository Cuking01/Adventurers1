template <class T> struct Policy {
    template <class U> static constexpr int score(U x);
};
template <class X> template <class Y> constexpr int Policy<X>::score(Y y) {
    return int(y) + 2;
}
static_assert(Policy<int>::score(3) == 5);

int main() {
    return Policy<int>::score(4);
}
