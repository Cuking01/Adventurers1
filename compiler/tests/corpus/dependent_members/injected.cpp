template <class T> struct Policy {
    T points;
    template <class U> Policy score(U x, Policy a);
};
template <class X> template <class V> Policy<X> Policy<X>::score(V x, Policy<X> b) {
    return Policy<X>{points + X(x) + b.points};
}

int main() {
    return Policy<int>{1}.score(2.5, Policy<int>{3}).points;
}
