constexpr int score(int x) {
    return x + 3;
}
constexpr int other(int x) {
    return x * 4;
}
constexpr auto get = &score;
constexpr int apply(int x) {
    auto score = other;
    auto get = score;
    return get(x);
}
static_assert(apply(4) == 16);
static_assert(get(4) == 7);
int main() {
    return apply(7) + get(4);
}
