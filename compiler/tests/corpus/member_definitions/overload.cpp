struct Policy {
    template <class T> int score(T*);
    template <class T> int score(T);
};
template <class U> int Policy::score(U n) {
    return int(n) + 1;
}
template <class V> int Policy::score(V* q) {
    return *q * 2;
}
int main() {
    int n = 4;
    return Policy{}.score(n) + Policy{}.score(&n);
}
