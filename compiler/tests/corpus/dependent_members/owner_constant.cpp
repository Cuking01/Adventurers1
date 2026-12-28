template <int N> struct Policy {
    template <class U> int score(U x);
};
template <int M> template <class V> int Policy<M>::score(V x) {
    return M * int(x);
}

int main() {
    return Policy<2>{}.score(4) + Policy<3>{}.score(2);
}
