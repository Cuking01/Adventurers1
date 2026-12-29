struct Score {
    constexpr int operator()(int a) const { return a + 4; }
} score;
struct Stateless {
    int value;
    constexpr int operator()(int a) const { return a - 1; }
} stateless{42};
static_assert(score(4) == 8 && stateless(4) == 3);
int main() {
    return score(5) * stateless(4);
}
