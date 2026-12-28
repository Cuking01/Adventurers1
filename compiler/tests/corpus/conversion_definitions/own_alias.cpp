class Score {
    using Count = int;
    int points;

  public:
    constexpr Score(int n) : points(n) {}
    constexpr operator Count() const;
};
constexpr Score::operator Count() const {
    return points + 1;
}
static_assert(int(Score{4}) == 5);
int main() {
    return Score{6};
}
