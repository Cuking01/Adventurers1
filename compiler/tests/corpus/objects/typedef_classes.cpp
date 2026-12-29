namespace Game {
typedef struct {
    int x, y;
} Point, *PointPtr;
typedef struct Score {
    int n;
} Amount;
} // namespace Game

struct Board {
    typedef struct {
        int value;
    } Rank;
    Rank rank;
};

int main() {
    Game::Point p{4, 1};
    Game::PointPtr ptr = &p;
    Game::Amount rate{10};
    Board board{{ptr->x}};
    typedef struct {
        int value;
    } Bonus;
    Bonus b{1};
    return board.rank.value * rate.n + p.y + b.value;
}
