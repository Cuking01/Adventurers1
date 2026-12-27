#include <algorithm>
struct Hero {
    int id;
    int speed;
};
constexpr int team(int priority) {
    Hero order[] = {{1, 7}, {2, 8}, {3, 7}};
    std::sort(order, order + 3, [priority](const auto& a, const auto& b) {
        if (a.speed != b.speed) return a.speed > b.speed;
        return a.id == priority && b.id != priority;
    });
    return order[0].id * 100 + order[1].id * 10 + order[2].id;
}
constexpr int first = team(1);
static_assert(first == 213);
static_assert(team(3) == 231);
int main() {
    return first + team(3);
}
