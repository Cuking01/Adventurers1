struct Narrow {
    template <class T> constexpr int operator-(T*) const { return 7; }
};
template <class T> constexpr int operator-(const Narrow&, T) {
    return 3;
}
template <class U> struct Generic {
    template <class T> constexpr int operator-(T) const { return 8; }
};
template <class T> constexpr int operator-(const Generic<int>&, T*) {
    return 5;
}
constexpr int check() {
    int value = 2;
    const Narrow a;
    const Generic<int> b;
    return 100 * (a - &value) + 10 * (b - &value) + (b - value);
}
static_assert(check() == 758);
int main() {
    return check();
}
