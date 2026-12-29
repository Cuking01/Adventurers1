class Board {
    int score = 18;

  public:
    int read() const {
        struct Query {
            static int run(const Board& board) { return board.score; }
        };
        return Query::run(*this);
    }
};

auto makeScore(int n) {
    struct Score {
        int points;
        explicit Score(int n) : points(n) {}
        int operator()() const { return points; }
    };
    return Score(n);
}

int main() {
    auto score = makeScore(24);
    return score() + Board{}.read();
}
