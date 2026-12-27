class Score {
  protected:
    int weight = 12;
    int rank(int x) const { return x * weight; }
};
class Strategy : private Score {
  public:
    using Score::rank;
};
int main() {
    Strategy s;
    return s.rank(3);
}
