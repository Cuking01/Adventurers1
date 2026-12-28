constexpr int N = 11;
template <int M> struct Policy {
    template <int I> static int score(int x = M + I + N);
};
int (*settings)(int) = Policy<2>::score<3>;
template <int N> template <int M> int Policy<N>::score(int value) {
    return value + M + N;
}

int main() {
    return Policy<2>::score<3>() + settings(5);
}
