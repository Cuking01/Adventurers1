constexpr int bonus = 100;
struct Base {
  protected:
    static constexpr int bonus = 4;
    static constexpr int scale(int n) { return bonus * n; }
};
struct Slot : Base {
    constexpr auto rank() const {
        return [=](int count) { return scale(count) + bonus; };
    }
    constexpr auto nested() const {
        return [] { return [] { return bonus; }(); };
    }
};
constexpr auto rank = Slot{}.rank();
constexpr auto step = Slot{}.nested();
static_assert(rank(2) == 12 && step() == 4);
int main() {
    return rank(3) + step();
}
