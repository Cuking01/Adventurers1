template <class T> struct Policy {};
template <class T> struct Policy<T*> {
    template <class U> int score(U x) const { return int(x) + 1; }
};
template <> template <> int Policy<int*>::score<>(double x) const {
    return int(x) + 4;
}
int main() {
    return Policy<int*>{}.score(5.0) + Policy<char*>{}.score(3.0);
}
