template <class A, class B> struct Pair {
    A x;
    B y;
};
template <class T, class U> using Flipped = Pair<U, T>;
template <class T, class U> int score(Flipped<T, U> pair) {
    T n = pair.y;
    U m = pair.x;
    return int(n * 10 + m);
}
int main() {
    return score(Pair<double, int>{1.5, 7});
}
