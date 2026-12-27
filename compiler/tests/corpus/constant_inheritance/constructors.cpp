struct Position {
    int x;
    constexpr explicit Position(int n) : x(n) {}
};
class Cost {
  protected:
    int value;
    constexpr explicit Cost(int n) : value(n) {}

  public:
    constexpr int cost() const { return value; }
};
class Skill : Position, public Cost {
    int bonus;

  public:
    constexpr Skill(int n) : Position(n + 1), Cost(x * 2), bonus(cost() - x) {}
    constexpr int total() const { return x + value + bonus; }
};
constexpr Skill skill(4);
static_assert(skill.total() == 20);
int main() {
    return Skill(6).total();
}
