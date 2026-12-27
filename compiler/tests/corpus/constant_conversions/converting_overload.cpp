struct Score {
    int n;
    constexpr explicit Score(int v) : n(v + 100) {}
    constexpr Score(double v) : n(int(v) * 2) {}
};
constexpr int read(Score s) {
    return s.n;
}
constexpr Score value = 7;
constexpr Score direct(7);
static_assert(value.n == 14 && direct.n == 107 && read(2) == 4);
int main() {
    Score a = 5;
    return a.n + read(5) + direct.n;
}
