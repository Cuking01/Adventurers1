struct Pair {
    int a, b;
};
constexpr Pair increase(Pair x = Pair{2, 4}) {
    ++x.a;
    return x;
}
struct Defaults {
    static constexpr auto pair = increase();
    static constexpr auto sum = pair.a + pair.b;
};
constexpr auto saved = Defaults::pair;
static_assert(Defaults::sum == 7 && saved.a == 3 && saved.b == 4);
int main() {
    constexpr auto copy = increase(saved);
    static_assert(copy.a == 4);
    return Defaults::sum * 100 + copy.a * 10 + increase().b;
}
