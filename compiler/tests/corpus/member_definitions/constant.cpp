struct Policy {
    template <class T> constexpr int score(T x) const;
};
template <class U> constexpr int Policy::score(U x) const {
    return int(x) + 2;
}
static_assert(Policy{}.score(3) == 5);
int main() {
    return Policy{}.score(4);
}
