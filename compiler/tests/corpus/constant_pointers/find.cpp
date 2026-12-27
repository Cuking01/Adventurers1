#include <algorithm>
#include <array>

struct Enough {
    int needed;
    constexpr bool operator()(int points) const { return points >= needed; }
};

constexpr std::array<int, 5> costs{3, 6, 4, 7, 4};
constexpr int option(int points) {
    auto pos = std::find_if(costs.begin(), costs.end(), Enough{points});
    if (pos == costs.end()) return -1;
    return 10 * (pos - costs.begin()) + std::count(costs.begin(), costs.end(), *pos);
}
static_assert(option(5) == 11 && option(7) == 31);
static_assert(option(9) == -1);
static_assert(std::find(costs.begin(), costs.end(), 4) == costs.data() + 2);
int main() {
    return option(6);
}
