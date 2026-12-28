constexpr int X = 11;
constexpr int Y = 14;
template <int M> struct Policy {
    template <int K = X + Y> int score(int v = M + K);
};
template <int X> template <int Y> int Policy<X>::score(int x) {
    return x;
}

int main() {
    return Policy<3>{}.score();
}
