struct Legacy {
    template <class T> constexpr int count(T x) const { return x * 2; }
};
struct Recent : Legacy {
    using Legacy::count;
    constexpr int count(int x) const { return x + 1; }
};
constexpr int test() {
    Recent r{};
    return r.count(4) + 10 * r.count<>(4);
}
static_assert(test() == 85);
int main() {
    return test();
}
