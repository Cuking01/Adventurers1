struct Board {
    int bonus = 4;
    int score(int x) const { return x + bonus; }
    int test(int hp) {
        auto live = [this, hp](int n) { return score(hp) + n; };
        auto saved = [*this](int n) { return bonus * n; };
        ++bonus;
        return live(1) * 10 + saved(2);
    }
};
int main() {
    Board board;
    return board.test(3);
}
