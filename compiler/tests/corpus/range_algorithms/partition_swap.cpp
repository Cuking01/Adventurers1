#include <algorithm>

namespace game {
struct Target { int hp; };
struct End { Target* end; };
bool operator==(Target* p, End e) { return p == e.end; }

int swaps;
void swap(Target& a, Target& b) {
    std::swap(a.hp, b.hp);
    ++swaps;
}
} // namespace game

int main() {
    game::Target x[]{{3}, {4}, {2}, {1}};
    std::ranges::iter_swap(x + 0, x + 1);
    if (game::swaps != 1 || x[0].hp != 4) return -2;
    auto tail = std::ranges::partition(x + 0, game::End{x + 4}, [](auto& t) { return t.hp <= 2; });
    if (tail.begin() != x + 2 || tail.end() != x + 4) return -1;
    return 10 * (x[0].hp + x[1].hp) + x[2].hp + x[3].hp;
}
