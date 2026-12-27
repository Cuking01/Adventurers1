constexpr int score(int n) {
    return n * n;
}
constexpr int gain(int n) {
    return n + 1;
}
constexpr auto table(bool x) {
    return x ? score : &gain;
}
constexpr int score_two(int n) {
    auto rule = table(n > 2);
    int result = rule(n);
    rule = table(n <= 2);
    return result + (*rule)(n);
}
constexpr auto choose = table(true);
static_assert(score_two(4) == 21);
static_assert(choose(5) == 25);
int main() {
    return choose(2) + score_two(8);
}
