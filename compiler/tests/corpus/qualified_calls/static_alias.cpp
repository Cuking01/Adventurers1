namespace rules {
template <class T> struct Policy {
    using Self = Policy;
    template <class U> static constexpr T score(U n) { return T(n) + 1; }
    static constexpr int read() { return Self::score(1) + Policy<T>::score(2) + rules::Policy<T>::score(3); }
};
} // namespace rules
static_assert(rules::Policy<int>::read() == 9);
int main() {
    return rules::Policy<int>::read();
}
