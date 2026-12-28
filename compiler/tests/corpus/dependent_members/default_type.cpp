template <class T> struct Policy {
    template <class U = T> int score(U points = U{3});
};
template <class X> template <class V> int Policy<X>::score(V points) {
    return int(points) + 1;
}

int main() {
    return Policy<int>{}.score();
}
