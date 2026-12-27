constexpr int run(int base) {
    int extra = 3;
    auto add = [base, &extra](int value) {
        extra += value;
        return base + extra;
    };
    base = 1;
    auto copy = add;
    int first = add(2);
    int second = copy(4);
    return first * 100 + second + extra;
}
constexpr int score = run(10);
static_assert(score == 1528);
int main() {
    return score + run(2);
}
