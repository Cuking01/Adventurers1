struct Row {
    int data[2];
};
struct Grid {
    Row rows[2];
};

constexpr Grid board{{Row{{1, 2}}, Row{{3, 4}}}};
constexpr Grid shift(Grid copy) {
    copy.rows[1].data[0] += copy.rows[0].data[0];
    return copy;
}
constexpr int score() {
    Grid first(board);
    Grid second{first};
    auto third = shift(second);
    first.rows[0].data[0] = 9;
    third.rows[1].data[0] += first.rows[0].data[0];
    return second.rows[0].data[0] * 100 + third.rows[1].data[0];
}
static_assert(score() == 113 && board.rows[1].data[0] == 3);

int main() {
    return score() + shift(board).rows[1].data[0];
}
