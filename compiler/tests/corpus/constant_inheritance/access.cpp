class Score {
  protected:
    int weight = 12;
    constexpr int rank(int x) const { return x * weight; }
};
class Strategy : private Score {
  public:
    using Score::rank;
};
constexpr int run() {
    Strategy s{};
    return s.rank(3);
}

static_assert(run() == 36);
int main() {
    return run();
}
