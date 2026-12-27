template <class T> struct Flag {
    T n;
};
template <class T> constexpr bool operator&&(Flag<T> a, int b) {
    return a.n != 0 || b != 0;
}
static_assert(Flag<int>{2} && 0);
int main() {
    int count = 0;
    Flag<int> q{0};
    bool yes = q && ++count;
    return count * 2 + yes;
}
