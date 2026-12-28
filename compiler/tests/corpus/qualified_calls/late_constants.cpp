template <int N> struct Policy {
    template <class T> static constexpr int score(T x);
    static constexpr int cap = score(N + 1);
    static constexpr int bonus = cap * 2;
};
template <int K> template <class V> constexpr int Policy<K>::score(V n) {
    return int(n) + K;
}
static_assert(Policy<3>::bonus == 14);
int main() {
    return Policy<3>::bonus + Policy<5>::cap;
}
