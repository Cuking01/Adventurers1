template <int M> struct Policy {
    static constexpr int N = 11;
    template <int K> int score(int v = M + K + N);
};
template <int N> template <int U> int Policy<N>::score(int x) {
    return x;
}

int main() {
    return Policy<3>{}.score<4>();
}
