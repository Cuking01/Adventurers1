#include <array>
#include <utility>
constexpr int run(int step) {
    std::array<std::pair<int, int>, 3> turns{{{1, 2}, {3, 4}, {5, 6}}};
    for (auto&& [cost, count] : turns)
        count += step * cost;
    int total = 0;
    for (const auto& [cost, count] : turns)
        total += cost * count;
    return total;
}
static_assert(run(2) == 114);
int main() {
    return run(1);
}
