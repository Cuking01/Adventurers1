template <int N> struct Policy {
    template <int M> int score(int x = N * 3 + M);
};
template <int M> template <int N> int Policy<M>::score(int points) {
    return M + points * N;
}

int main() {
    return Policy<3>{}.score<4>();
}
