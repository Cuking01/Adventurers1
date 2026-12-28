struct Field {
    int value;
    constexpr int operator,(const Field& other) const { return value + other.value; }
    constexpr bool operator||(Field other) const { return value && other.value; }
    constexpr explicit operator bool() const { return value != 0; }
};
struct Empty {};
constexpr int operator,(Empty, Empty) {
    return 1;
}
constexpr int operator&&(Empty, Empty) {
    return 2;
}
constexpr void touches(int& n) {
    ++n;
}
constexpr int score() {
    int n = 0;
    Field f{1};
    if (!(f || ++n)) return -1;
    if (Field{0} && ++n) return -2;
    if (f || Field{0}) return -3;
    int both = (f, Field{5});
    auto& ref = (f, n);
    ++ref;
    auto& saved = (touches(n), f);
    (f, touches(n));
    return n * 100 + both * 10 + saved.value;
}
static_assert(score() == 361);
int main() {
    return score();
}
