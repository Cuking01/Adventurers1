struct Scale {
    int base;
    constexpr int operator()(int n) const { return base * n; }
};
struct Rule {
    Scale score;
    constexpr int evaluate(int n) const { return score(n) + 1; }
};
constexpr Scale make(int n) {
    return Scale{n + 2};
}
constexpr Rule twice{{2}};
static_assert(twice.score(3) == 6 && twice.evaluate(4) == 9);
static_assert(make(3)(4) == 20);
int main() {
    return twice.evaluate(5) + make(2)(3);
}
