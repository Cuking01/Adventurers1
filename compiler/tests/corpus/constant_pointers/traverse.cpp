struct Move {
    int rank;
    int cost;
    constexpr int score() const { return rank * 10 - cost; }
    constexpr const Move* self() const { return this; }
};
constexpr Move picks[] = {{2, 7}, {3, 4}, {1, 5}};

constexpr const Move* best(const Move* first, const Move* last) {
    if (first == last) return nullptr;
    const Move* winner = first;
    for (++first; first < last; ++first)
        if (first->score() > winner->score()) winner = first;
    return winner;
}
static_assert(best(picks, picks + 3) == &picks[1]);
static_assert(best(picks, picks) == nullptr);
static_assert(picks[0].self()->rank == 2);
int main() {
    return best(picks, picks + 3)->cost;
}
