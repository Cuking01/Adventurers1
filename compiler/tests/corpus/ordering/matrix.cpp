template <class T> struct Kind {
    static constexpr int value = 0;
};
template <class T, unsigned N> struct Kind<T[N]> {
    static constexpr int value = 1;
};
template <class T, unsigned N, unsigned M> struct Kind<T[N][M]> {
    static constexpr int value = 2;
};
template <class T, unsigned N> struct Kind<T[N][N]> {
    static constexpr int value = 3;
};
int main() {
    return Kind<int[4]>::value * 100 + Kind<int[3][2]>::value * 10 + Kind<char[2][2]>::value;
}
