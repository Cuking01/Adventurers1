#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <type_traits>
struct Actor {
    int id, hp;
    constexpr int power() const { return 8 - hp; }
    constexpr bool before(const Actor& b) const { return id < b.id; }
};
constexpr int run() {
    Actor foes[] = {{4, 6}, {2, 9}, {1, 5}, {7, 7}};
    auto stop = std::ranges::partial_sort(foes, foes + 2, {}, &Actor::hp);
    if (stop != foes + 4 || foes[0].hp != 5 || foes[1].hp != 6) return -1;
    auto nth = std::ranges::nth_element(foes, foes + 2, foes + 4, {}, &Actor::id);
    if (nth != stop || foes[2].id != 4) return -2;
    auto end = std::ranges::sort(foes, {}, &Actor::power);
    if (end != stop || foes[0].hp != 9) return -3;
    end = std::ranges::sort(foes, &Actor::before);
    return 10 * foes[0].id + foes[3].id;
}
static_assert(run() == 17);
int main() {
    return run();
}
