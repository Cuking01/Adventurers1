#include <type_traits>
#include <utility>
constexpr int swapCost(int hp) {
    int mp = 3;
    std::pair<int&, int&> pools{hp, mp};
    auto [x, y] = pools;
    static_assert(std::is_same_v<decltype(x), int&>);
    x -= y;
    y += 1;
    return hp * 10 + mp;
}
static_assert(swapCost(7) == 44);
int main() {
    return swapCost(8);
}
