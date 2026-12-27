struct Position {
    int value;
};
struct Slot : Position {
    int owner;
};
constexpr void update(Position& pos) {
    pos.value += 2;
}
constexpr bool pointsTo(const Position& pos, const Position* original) {
    return &pos == original;
}
constexpr int read(Position pos) {
    return pos.value;
}
constexpr int run(int n) {
    Position pos{n};
    Slot slot{{n + 1}, 1};
    update({pos});
    update({slot});
    return read({slot}) * 100 + pos.value * 10 + pointsTo({pos}, &pos);
}
static_assert(run(1) == 431);
int main() {
    return run(4);
}
