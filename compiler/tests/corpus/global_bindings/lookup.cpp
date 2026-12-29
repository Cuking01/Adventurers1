struct Empty {};
struct Point {
    int x;
    int y;
};
struct Tag : Empty, Point {};
namespace party {
Tag ally{{}, {4, 5}};
auto& [hp, mp] = ally;
} // namespace party
namespace enemy {
Point target{8, 7};
auto& [hp, mp] = target;
} // namespace enemy
using party::mp;
int hp = enemy::hp;
int& ally = party::hp;
int boost() {
    auto change = [] {
        party::hp += 3;
        return mp++;
    };
    int hp = change();
    return 100 * hp + 10 * ally + ::hp;
}
int main() {
    enemy::hp -= 3;
    int score = boost();
    if (&party::ally.x != &ally || party::mp != 6 || enemy::hp != 5) return -1;
    return score;
}
