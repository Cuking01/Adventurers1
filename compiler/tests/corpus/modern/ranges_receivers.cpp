#include <algorithm>
#include <functional>
#include <ranges>

struct Status {
    int hp;
    int mana;
    int total() const { return hp + mana; }
    bool alive() const { return hp > 0; }
};
struct Ally : Status {
    int slot;
};

int main() {
    Ally team[] = {{{0, 10}, 1}, {{15, 4}, 2}, {{12, 3}, 3}};
    Ally* links[] = {team + 1, team + 2, team};
    std::reference_wrapper<const Ally> view[] = {std::cref(team[2]), std::cref(team[1]), std::cref(team[0])};
    if (std::ranges::find(links, team + 2) != links + 1) return -1;
    auto active = std::ranges::find_if(links, &Status::alive);
    auto lowest = std::ranges::min_element(view, {}, &Status::hp);
    auto highest = std::ranges::max_element(team, {}, &Status::total);
    auto exact = std::ranges::find(links, 12, &Status::hp);
    return 1000 * (*active)->slot + 100 * lowest->get().slot + 10 * highest->slot + (*exact)->slot;
}
