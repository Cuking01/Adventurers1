#include <type_traits>

namespace party {
int stats[3] = {4, 5, 6};
auto [a, b, c] = stats;
auto& [first, second, last] = stats;
const auto& [lo, mid, hi] = stats;
auto&& [x, y, z] = stats;
static_assert(std::is_same_v<decltype(lo), const int>);
int* saved = &second;
int old = *saved;
int update(int by) {
    y += by;
    return b * 100 + *saved * 10 + mid;
}
} // namespace party

struct Slot {
    int value;
};
Slot team[] = {{1}, {2}};
auto [left, right] = team;
auto& [front, back] = team;

int main() {
    using namespace party;
    *saved += 2;
    b += 3;
    back.value += 4;
    int v = update(2);
    if (&first + 2 != &last || saved != &stats[1] || &x != &first) return -1;
    if (&a + 2 != &c || &b == &second) return -2;
    if (right.value != 2 || &back != &team[1] || front.value != 1) return -3;
    return v + old + left.value + back.value;
}
