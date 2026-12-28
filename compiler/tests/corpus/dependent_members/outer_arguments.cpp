template <class T> struct Policy {
    T base;
    template <class U> T score(U x, T bonus = T{1}) const;
};
template <class X> template <class V> X Policy<X>::score(V points, X extra) const {
    return base + X(points) + extra;
}

int main() {
    return Policy<int>{4}.score(3.5);
}
