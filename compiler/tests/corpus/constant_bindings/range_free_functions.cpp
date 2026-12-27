struct Slot {
    int owner;
    int score;
};
struct Team {
    Slot items[3];
};
constexpr Slot* begin(Team& team) {
    return team.items;
}
constexpr Slot* end(Team& team) {
    return team.items + 3;
}
constexpr int choose(Team team) {
    for (auto& [owner, score] : team)
        if (score >= 7) return owner;
    return -1;
}
constexpr Team examples{{{1, 2}, {2, 7}, {3, 10}}};
static_assert(choose(examples) == 2);
int main() {
    return choose(examples);
}
