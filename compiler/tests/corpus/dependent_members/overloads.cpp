template <class T> struct Policy {
    template <class U> int score(U);
    template <class U> int score(U*);
};
template <class X> template <class V> int Policy<X>::score(V* points) {
    return *points * 2;
}

template <class Y> template <class W> int Policy<Y>::score(W points) {
    return int(points) + 1;
}

int main() {
    int points = 4;
    return Policy<int>{}.score(&points) + Policy<double>{}.score(points);
}
