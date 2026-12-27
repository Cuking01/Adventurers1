template <class... F> struct Overload : F... {
    using F::operator()...;
};
template <class... F> Overload(F...) -> Overload<F...>;

int main() {
    int bonus = 8;
    auto rank = Overload{[](int hp) { return hp + 1; }, [bonus](double mp) { return int(mp * 2) + bonus; }};
    return rank(4) * 100 + rank(3.5);
}
