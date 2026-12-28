template <int N> struct Policy {
    template <class U> int score(U x) { return N + x; }

    template <class U> int total(U x);
};
template <int M> template <class V> int Policy<M>::total(V x) {
    return score(x) * 2;
}

int main() {
    return Policy<5>{}.total(3) + Policy<7>{}.total(2);
}
