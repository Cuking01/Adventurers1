struct Spell {
    int boost;
    static constexpr int cost(int n) { return n + 1; }
    constexpr int cost(double n) const { return boost + static_cast<int>(n); }
};
constexpr int total() {
    int (*flat)(int) = &Spell::cost;
    int (Spell::*bonus)(double) const = &Spell::cost;
    Spell skill{4};
    return flat(8) + (skill.*bonus)(3.5);
}
static_assert(total() == 16);
int main() {
    return total();
}
