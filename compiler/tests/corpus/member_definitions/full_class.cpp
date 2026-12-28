template <class> struct Policy;
template <> struct Policy<int> {
    template <class T> int score(T n) const;
};
template <class U> int Policy<int>::score(U n) const {
    return int(n) + 2;
}
int main() {
    return Policy<int>{}.score(4);
}
