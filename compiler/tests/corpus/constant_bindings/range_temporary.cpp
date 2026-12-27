#include <array>
struct Slot {
    int rank;
    int points;
};
constexpr std::array<Slot, 2> order(int n) {
    return std::array<Slot, 2>{{{1, n}, {2, n + 1}}};
}
constexpr int run(int n) {
    int total = 0;
    for (auto&& [rank, points] : order(n)) {
        points += rank;
        total += points;
    }
    std::array<Slot, 0> empty{};
    for (auto [rank, points] : empty)
        total += rank * points;
    return total;
}
static_assert(run(2) == 8);
int main() {
    return run(4);
}
