template <class T> struct Policy {
    template <class U> auto score(U x) const -> decltype(x + x);
};
template <class X> template <class V> auto Policy<X>::score(V points) const -> decltype(points + points) {
    return points + points;
}

int main() {
    return Policy<int>{}.score(4);
}
