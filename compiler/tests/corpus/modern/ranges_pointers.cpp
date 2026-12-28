#include <algorithm>
#include <ranges>
struct Actor {
    Actor* target;
    int slot;
    Actor* victim() const { return target; }
};
int main() {
    Actor team[3]{{nullptr, 1}, {nullptr, 2}, {nullptr, 3}};
    team[1].target = &team[0];
    team[2].target = &team[0];
    auto first = std::ranges::find(team, &team[0], &Actor::target);
    auto count = std::ranges::count(team, &team[0], &Actor::victim);
    auto extra = std::ranges::find(team, team + 3, &team[0], &Actor::target);
    auto lost = std::ranges::find(team, &team[1], [](const Actor& hero) { return hero.target; });
    if (lost != team + 3 || extra != first) return -1;
    const Actor* target = &team[0];
    if (std::ranges::find(team, target, &Actor::target) != first) return -2;
    // Now the targets are ordered within the same array.
    team[0].target = &team[0];
    team[2].target = &team[1];
    auto lower = std::ranges::lower_bound(team, &team[1], {}, &Actor::target);
    auto upper = std::ranges::upper_bound(team, &team[0], std::ranges::less{}, &Actor::target);
    auto group = std::ranges::equal_range(team, &team[0], {}, &Actor::target);
    if (!std::ranges::binary_search(team, &team[0], {}, &Actor::target)) return -3;
    if (lower != upper || upper != team + 2 || group.size() != 2) return -4;

    // With an ordinary value as third argument, the pointer is the end.
    int values[]{1, 2, 2, 3};
    auto position = std::ranges::find(values, values + 4, 3);
    return 100 * first->slot + 10 * count + *position;
}
