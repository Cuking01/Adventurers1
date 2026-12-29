namespace N {
auto pulse = [](int n) { return 2 * n; };
} // namespace N
auto pulse = [](auto x) { return x + 100; };
constexpr int evaluate(int value) {
    auto pulse = [](int i) { return i + 2; };
    return pulse(value) + N::pulse(value) + ::pulse(value);
}
static_assert(evaluate(5) == 122);
struct Group {
    static constexpr int pulse(int x) { return x - 1; }
    constexpr int run(int n) const { return pulse(n); }
};
static_assert(Group{}.run(5) == 4);
int main() {
    return evaluate(7) + Group{}.run(2);
}
