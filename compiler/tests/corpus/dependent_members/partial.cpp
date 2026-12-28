template <class T> struct Policy {
    template <class U> int score(U x) const;
};
template <class T> struct Policy<T*> {
    int score(int points) { return points * 3; }
};
template <class X> template <class V> int Policy<X>::score(V points) const {
    return int(points) + 2;
}

int main() {
    return Policy<int>{}.score(4) + Policy<int*>{}.score(4);
}
