#include <algorithm>
#include <ranges>
struct Unit {
    int id;
    Unit(int n) : id(n) {}
    Unit(const Unit&) = delete;
    Unit& operator=(const Unit&) = delete;
    Unit(Unit&& u) : id(u.id) { u.id = -1; }
    Unit& operator=(Unit&& u) {
        if (this != &u) {
            id = u.id;
            u.id = -1;
        }
        return *this;
    }
    int tier() const { return id % 3; }
};

bool intact(const Unit* a) {
    bool used[12]{};
    for (int i = 0; i < 12; ++i) {
        int id = a[i].id;
        if (id < 0 || id >= 12 || used[id]) return false;
        used[id] = true;
    }
    return true;
}

int main() {
    Unit enemies[] = {11, 4, 1, 6, 9, 3, 8, 0, 10, 5, 7, 2};
    auto end = std::ranges::stable_sort(enemies, {}, &Unit::tier);
    if (end != enemies + 12 || !intact(enemies)) return -1;
    if (enemies[0].id != 6 || enemies[3].id != 0 || enemies[4].id != 4 || enemies[8].id != 11) return -2;
    auto rank = [](const Unit& u) { return u.id % 4; };
    if (std::ranges::partial_sort(enemies, enemies + 5, {}, rank) != end || !intact(enemies)) return -3;
    for (int i = 0; i < 5; ++i)
        if (rank(enemies[i]) != i / 3) return -4;
    if (std::ranges::nth_element(enemies, enemies + 6, std::ranges::greater{}, &Unit::tier) != end) return -5;
    if (!intact(enemies) || enemies[6].tier() != 1) return -6;
    for (int i = 0; i < 6; ++i)
        if (enemies[i].tier() < 1) return -7;
    for (int i = 7; i < 12; ++i)
        if (enemies[i].tier() > 1) return -8;
    std::ranges::sort(enemies, {}, &Unit::id);
    return enemies[0].id + 10 * enemies[11].id;
}
