struct Rank {
    int value;
};
constexpr Rank choose(bool left, const Rank& a, const Rank& b) {
    return left ? a : b;
}
constexpr Rank safe(int denominator) {
    return denominator ? Rank{12 / denominator} : Rank{5};
}
constexpr int probe() {
    Rank a{2}, b{3};
    auto winner = choose(true, a, b);
    winner.value += safe(0).value;
    const Rank& other = choose(false, a, b);
    return winner.value * 100 + a.value * 10 + other.value;
}
static_assert(probe() == 723 && safe(3).value == 4);
int main() {
    return probe() + safe(2).value;
}
