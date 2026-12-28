struct Position {
    int x;
    constexpr Position(int n) : x(n) {}
    Position(const Position&) = delete;
};
constexpr int score() {
    auto origin(Position{4});
    auto& a(origin);
    auto&& b{a};
    b.x += 3;
    int& component{origin.x};
    ++component;
    const auto& same{a};
    const Position& temp{Position{3}};
    return (&same == &origin ? same.x * 10 : 0) + temp.x;
}
static_assert(score() == 83);
int main() {
    return score();
}
