#include <algorithm>
#include <array>
struct Unit {
    int hp;
    int id;
};
constexpr int run() {
    Unit team[] = {{41, 1}, {8, 2}, {22, 3}};
    std::array<Unit*, 3> order{&team[0], &team[1], &team[2]};
    std::sort(order.begin(), order.end(), [](const Unit* a, const Unit* b) { return a->hp < b->hp; });
    order[0]->hp += 5;
    return 100 * order[0]->id + 10 * order[1]->id + order[2]->id + team[1].hp;
}
static_assert(run() == 244);
int main() {
    return run();
}
