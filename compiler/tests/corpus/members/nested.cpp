class Board {
    int points = 7;
public:
    using Index = int;
    enum class Turn { left = 2, right = 4 };
    struct Cell {
        Index read(const Board& board, Turn t) const;
    };
    Cell make() const;
};
Board::Cell Board::make() const { return Cell{}; }
int Board::Cell::read(const Board& b, Turn turn) const {
    return b.points * 10 + static_cast<int>(turn);
}
int main() {
    Board b;
    return b.make().read(b, Board::Turn::right);
}
