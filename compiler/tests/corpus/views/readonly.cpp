#include <algorithm>
#include <span>

struct Unit {
    int hp;
    int slot;
};

int select(std::span<const Unit> enemies) {
    auto weaker = [](const Unit& a, const Unit& b) { return a.hp < b.hp; };
    auto first = enemies.begin();
    auto last = enemies.end();
    auto target = std::min_element(first, last, weaker);
    return target == last ? -1 : target->slot;
}

int main() {
    const Unit team[] = {{65, 1}, {8, 2}, {8, 3}, {41, 4}};
    std::span<const Unit> enemies(team, team + 4);
    return select(enemies) * 100 + select(enemies.last(2)) * 10 + select(enemies.last(0));
}
