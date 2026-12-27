constexpr double half(bool integral) {
    return (integral ? 3 : 5.0) / 2;
}

constexpr int scale(int x) { return 2 * x; }
constexpr double scale(double x) { return 3 * x; }

constexpr int score(int n) {
    auto value = half(true);
    while (n-- > 0) value += half(false);
    return static_cast<int>(scale(value)) + scale(4);
}

constexpr int points = score(3);
static_assert(half(true) == 1.5 && half(false) == 2.5);
static_assert(points == 35);
int main() {
    return score(5) - points;
}
