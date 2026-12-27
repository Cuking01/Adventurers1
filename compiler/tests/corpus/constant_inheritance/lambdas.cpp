template <class... F> struct Overload : F... {
    using F::operator()...;
};
template <class... F> Overload(F...) -> Overload<F...>;
constexpr auto build(int bonus) {
    return Overload{[](int hp) { return hp + 1; }, [bonus](double mp) { return int(mp * 2) + bonus; }};
}
constexpr auto rank = build(8);
static_assert(rank(4) == 5 && rank(3.5) == 15);
int main() {
    return rank(4) * 100 + rank(3.5);
}
