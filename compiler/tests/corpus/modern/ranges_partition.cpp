#include <algorithm>
#include <ranges>
struct Actor {
    int id, hp;
    constexpr bool alive() const { return hp > 0; }
};
constexpr int trial() {
    Actor team[] = {{1, 0}, {2, 9}, {3, 0}, {4, 3}, {5, 8}};
    auto ok = [](int n) { return n > 0; };
    if (std::ranges::is_partitioned(team, ok, &Actor::hp)) return -1;
    auto rest = std::ranges::partition(team, ok, &Actor::hp);
    if (rest.size() != 2 || !std::ranges::is_partitioned(team, &Actor::alive)) return -2;
    if (std::ranges::partition_point(team, &Actor::alive) != rest.begin()) return -3;
    auto first = std::ranges::subrange(team + 0, rest.begin());
    std::ranges::partial_sort(first, team + 2, {}, &Actor::hp);
    return 10 * team[0].id + team[1].id;
}
static_assert(trial() == 45);
int main() {
    return trial();
}
