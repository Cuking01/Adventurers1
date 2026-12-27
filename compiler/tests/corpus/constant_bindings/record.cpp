struct Score {
    int attack;
    int bonus;
};
constexpr Score rate(int& turns) {
    ++turns;
    return {turns, 4};
}
constexpr int play(int turns) {
    auto&& [x, bonus] = rate(turns);
    x += bonus;
    auto [copy, count] = rate(turns);
    return x * 100 + copy * 10 + turns + count;
}
static_assert(play(1) == 637);
int main() {
    return play(2);
}
