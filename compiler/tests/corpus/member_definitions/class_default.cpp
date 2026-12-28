struct Policy {
    static constexpr int bonus = 3;
    template <class T> int score(T x, int delta = bonus);
};
template <class U> int Policy::score(U n, int k) {
    return int(n) + k;
}
int main() {
    return Policy{}.score(4);
}
