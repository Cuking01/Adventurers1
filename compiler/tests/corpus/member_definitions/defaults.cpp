struct Policy {
    template <class T, class U = T> int score(T n, U bonus = U{3});
};
template <class X, class Y> int Policy::score(X x, Y y) {
    return int(x) + int(y);
}
int main() {
    return Policy{}.score(4);
}
