struct Scale {
    constexpr int operator()(int x) const { return x + 1; }
    template <class T> constexpr int operator()(T x) const { return 2 * x; }
};
constexpr int test() {
    Scale s{};
    return s(7) + s.operator()<>(7);
}
static_assert(test() == 22);
int main() {
    return test();
}
