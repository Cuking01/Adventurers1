struct Policy {
    template <class T> int score(T) &;
    template <class T> int score(T) const&;
};
template <class U> int Policy::score(U x) const& {
    return int(x) + 1;
}
template <class V> int Policy::score(V x) & {
    return int(x) * 2;
}
int main() {
    Policy a;
    const Policy b{};
    return a.score(3) + b.score(4);
}
