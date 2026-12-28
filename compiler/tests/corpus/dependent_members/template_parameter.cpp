template <class T> struct Wrap {
    T points;
};
template <class T> struct Policy {
    template <template <class> class U> T score(T x);
};
template <class X> template <template <class> class V> X Policy<X>::score(X points) {
    V<X> x{points};
    return x.points;
}

int main() {
    return Policy<int>{}.score<Wrap>(4);
}
