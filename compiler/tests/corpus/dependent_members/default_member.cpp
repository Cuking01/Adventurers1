template <class T> struct Policy {
    static constexpr int K = 3;
    template <class U> int score(U x, int bonus = K);
};
template <class X> template <class V> int Policy<X>::score(V points, int k) {
    return int(points) + k + K;
}

int main() {
    return Policy<int>{}.score(4);
}
