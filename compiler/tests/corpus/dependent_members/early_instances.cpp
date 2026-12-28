template <class T> struct Policy {
    template <class U> int score(U x) const;
};
Policy<int> a;
template <class X> template <class V> int Policy<X>::score(V points) const {
    return int(points) + 2;
}

int main() {
    return a.score(4) + Policy<double>{}.score(5);
}
