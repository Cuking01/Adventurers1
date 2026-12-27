#include <tuple>
constexpr int run(int boost) {
    std::tuple<int, int, int> abilities[] = {{2, 3, 1}, {3, 4, 2}};
    for (auto& [cost, power, level] : abilities)
        power += boost * level;
    int result = 0;
    for (auto [cost, power, level] : abilities)
        result += cost * power + level;
    return result;
}
static_assert(run(2) == 37);
int main() {
    return run(1);
}
