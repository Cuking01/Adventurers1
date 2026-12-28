struct Policy {
    template <class T> int score(T x) const;
};
template int Policy::score<int>(int) const;
template <class U> int Policy::score(U x) const {
    return int(x) + 2;
}
int main() {
    return Policy{}.score(4);
}
