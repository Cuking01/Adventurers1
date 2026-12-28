struct Config {
    int N = 5;
};
template <int N> struct Policy {
    template <int K = Config{}.N + N> int score(int v = K);
};
template <int M> template <int Q> int Policy<M>::score(int v) {
    return v;
}

int main() {
    return Policy<3>{}.score();
}
