template <class T> struct Policy {
    template <class U> struct Data;
    template <class U> T score(U points);
};
template <class X> template <class V> struct Policy<X>::Data {
    V points;
};
template <class X> template <class V> X Policy<X>::score(V points) {
    Data<V> x{points};
    return X(x.points);
}

int main() {
    return Policy<int>{}.score(4);
}
