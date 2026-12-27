struct State {
    int n;

  private:
    constexpr int score(int m) const { return n * m; }

  public:
    static constexpr auto operation = &State::score;
    constexpr int read() const { return (this->*operation)(3); }
};
constexpr int use(const State& s) {
    return (s.*State::operation)(4);
}
constexpr State s{8};
static_assert(use(s) == 32);
static_assert(s.read() == 24);
int main() {
    auto op = State::operation;
    return (s.*op)(5) + s.read();
}
