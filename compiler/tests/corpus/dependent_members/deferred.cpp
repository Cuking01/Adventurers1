template <class T> struct Policy {
    template <class U> int score(U x) const;
};
template <class X> template <class V> int Policy<X>::score(V points) const {
    return points.value;
}

int main() {
    return int(sizeof(Policy<int>) != 0) + 3;
}
