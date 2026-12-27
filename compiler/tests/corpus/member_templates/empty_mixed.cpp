struct Gain {
    constexpr int apply(int n) const { return n; }
    template <class T = int> static constexpr T apply(T n) { return n + 1; }
};
struct Cost {
    static constexpr int apply(int n) { return n; }
    template <class T = int> constexpr T apply(T n) const { return n * 2; }
};
constexpr auto add = &Gain::apply<>;
constexpr auto mul = &Cost::apply<>;
constexpr int test() {
    Cost cost{};
    return add((cost.*mul)(4));
}
static_assert(test() == 9);
int main() {
    return test();
}
