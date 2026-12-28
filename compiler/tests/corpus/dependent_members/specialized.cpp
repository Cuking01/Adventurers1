template <class T> struct Policy {
    template <class U> int score(U x) const;
};
template <> template <> int Policy<int>::score<int>(int points) const {
    return points * 3;
}

template <class X> template <class V> int Policy<X>::score(V points) const {
    return int(points) + 2;
}

int main() {
    return Policy<int>{}.score(4) + Policy<int>{}.score(3.5);
}
