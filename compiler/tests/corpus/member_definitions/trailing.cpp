struct Policy {
    template <class T> auto score(T n) const -> decltype(n + n);
};
template <class U> auto Policy::score(U x) const -> decltype(x + x) {
    return x + x;
}
int main() {
    return Policy{}.score(4);
}
