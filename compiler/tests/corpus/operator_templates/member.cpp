template <class T> struct Holder {
    T value;
    template <class U> Holder& operator=(U&& other) {
        value = other;
        return *this;
    }
    template <class I> constexpr T operator[](I i) const { return value + i; }
    template <class U> constexpr int operator*(U x) const { return value * x; }
};
static_assert(Holder<int>{3} * 7 == 21);
static_assert(Holder<int>{5}[3] == 8);
int main() {
    Holder<int> h{0};
    h = 7;
    int i = 3;
    return h[i] + h * 6;
}
