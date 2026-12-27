struct Level {
    int n;
    consteval operator int() const { return 3 * n; }
    consteval explicit operator bool() const { return n > 1; }
};
constexpr int value = Level{4};
consteval int cost(Level level) {
    return level;
}
static_assert(Level{3} && value == 12);
int main() {
    return value + cost(Level{2});
}
