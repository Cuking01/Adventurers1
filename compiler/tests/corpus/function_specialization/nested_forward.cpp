template <class T> struct Policy {
    template <class U> int score(U n) const;
};
template <> template <> int Policy<int>::score<double>(double n) const {
    return int(n) + 4;
}
int main() {
    return Policy<int>{}.score(4.0);
}
