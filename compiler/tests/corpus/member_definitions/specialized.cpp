struct Policy {
    template <class T> int score(T x) const;
};
template <> int Policy::score<int>(int n) const {
    return n + 7;
}
template <class U> int Policy::score(U v) const {
    return int(v) + 2;
}
int main() {
    return Policy{}.score(3) + Policy{}.score(2.5);
}
