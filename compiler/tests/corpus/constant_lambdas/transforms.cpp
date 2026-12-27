#include <algorithm>
#include <numeric>
constexpr int energy(int count) {
    int units[] = {4, 2, 3};
    std::transform(units, units + 3, units, [count](int raw) { return count * raw; });
    return std::accumulate(units, units + 3, 0, [](int sum, int x) { return sum + x * x; });
}
static_assert(energy(2) == 116);
int main() {
    return energy(3);
}
