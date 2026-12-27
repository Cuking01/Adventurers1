#include <algorithm>
#include <numeric>

struct Valid {
    int limit;
    constexpr bool operator()(int value) const { return value <= limit; }
};
constexpr int use(int budget) {
    int values[] = {7, 2, 4, 3, 9};
    int accepted[5] = {};
    auto end = std::copy_if(values, values + 5, accepted, Valid{budget});
    if (!std::all_of(accepted, end, Valid{budget})) return -1;
    return std::accumulate(accepted, end, 0);
}
static_assert(use(4) == 9);
static_assert(use(0) == 0);
int main() {
    return use(7);
}
