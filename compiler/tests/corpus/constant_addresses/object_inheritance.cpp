struct Base {
    static constexpr int score = 2;
    int level = 3;
};
struct Added : Base {
    static constexpr int level = 6;
};
struct Hidden : Base {
    int score = 4;
};
class Private {
    static constexpr int bonus = 5;

  public:
    constexpr int read() const { return this->bonus; }
};
constexpr int rank() {
    Added board{};
    const Added* ptr = &board;
    Hidden hidden{};
    return ptr->score + ptr->level * 10 + hidden.score + Private{}.read();
}
static_assert(rank() == 71);
int main() {
    return rank();
}
