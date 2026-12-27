#include <algorithm>
#include <array>
struct Action {
    int rank;
    constexpr Action(int rank) : rank(rank) {}
    Action(const Action&) = delete;
    Action& operator=(const Action&) = delete;
    constexpr Action(Action&&) = default;
    constexpr Action& operator=(Action&&) = default;
};
struct Better {
    constexpr bool operator()(const Action& a, const Action& b) const { return a.rank > b.rank; }
};
constexpr int sortActions() {
    std::array<Action, 3> choices{Action{2}, Action{5}, Action{4}};
    std::sort(choices.begin(), choices.end(), Better{});
    return 100 * choices[0].rank + 10 * choices[1].rank + choices[2].rank;
}
static_assert(sortActions() == 542);
int main() {
    return sortActions();
}
