struct Score {
    int n;
    constexpr operator int&() { return n; }
    constexpr operator const int&() const { return n; }
};
constexpr void bump(int& x) {
    x += 3;
}
constexpr int evaluate(Score score) {
    int& value = score;
    const Score& view = score;
    const int& old = view;
    value += 2;
    bump(score);
    static_cast<int&>(score) += 4;
    return old * 10 + score.n;
}

constexpr Score sample{1};
constexpr int initial = sample;
static_assert(initial == 1 && evaluate(sample) == 110);
int main() {
    return initial + evaluate(Score{3});
}
