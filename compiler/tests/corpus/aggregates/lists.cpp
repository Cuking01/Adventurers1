#include <initializer_list>
struct Tick {
    int value;
};
struct Team {
    int scores[2];
};
struct Label {
    const char name[4];
};
constexpr int total(std::initializer_list<Tick> turns) {
    int result = 0;
    for (auto turn : turns)
        result += turn.value;
    return result;
}
constexpr int read(Team team) {
    return team.scores[0] + team.scores[1];
}
constexpr int letter(Label label) {
    return label.name[1];
}
constexpr int run(int n) {
    return total({{n}, {n + 1}}) * 1000 + read({n}) * 100 + letter({"go"});
}
static_assert(run(2) == 5311);
int main() {
    return run(3);
}
