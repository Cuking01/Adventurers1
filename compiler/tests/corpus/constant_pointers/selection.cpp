#include <algorithm>
#include <numeric>
constexpr int choose() {
    int costs[] = {8, 1, 4, 2, 5, 3, 9, 6, 7, 0};
    int* end = costs + 10;
    auto cheap = [](int n) { return n < 5; };
    auto split = std::partition(costs, end, cheap);
    if (split != costs + 5 || !std::is_partitioned(costs, end, cheap)) return -1;
    std::nth_element(costs, costs + 6, end);
    if (costs[6] != 6) return -2;
    std::partial_sort(costs, costs + 4, end);
    if (!std::is_sorted(costs, costs + 4)) return -3;
    auto shifted = std::rotate(costs, costs + 2, costs + 4);
    if (*shifted != 0) return -4;
    std::inclusive_scan(costs, costs + 4, costs);
    return costs[3];
}
static_assert(choose() == 6);
int main() {
    return choose();
}
