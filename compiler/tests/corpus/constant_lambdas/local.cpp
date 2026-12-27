constexpr int total(int base) {
    constexpr auto bump = [](int x) { return x + 1; };
    constexpr auto bonus = [scale = 3](auto x) { return x * scale; };
    return bonus(bump(base));
}
static_assert(total(4) == 15);
int main() {
    return total(7);
}
