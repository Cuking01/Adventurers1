template <class T> constexpr int rank(T n) {
    return n + 50;
}
constexpr int score(int n) {
    return n * 3;
}
using Rank = int (*)(int);
struct Team {
    Rank rank;
    constexpr int run(int n) const {
        auto first = [this](int value) { return rank(value); };
        auto second = [*this](int value) {
            Rank rule = rank;
            return rule(value);
        };
        return first(n) + second(n + 1);
    }
};
static_assert(Team{score}.run(3) == 21);
int main() {
    return Team{score}.run(4);
}
