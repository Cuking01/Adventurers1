template <typename A> int score(A);
template <typename A> int score(A*);
template <> int score<int>(int a) {
    return a + 10;
}

template <class T> int score(T x) {
    return int(x) * 3;
}
template <class P> int score(P* p) {
    return score(*p) + 1;
}

int main() {
    int n = 4;
    return score(n) + score(&n) + score(2.0);
}
