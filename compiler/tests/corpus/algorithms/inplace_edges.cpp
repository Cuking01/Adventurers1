#include <algorithm>
#include <functional>

int main() {
    int cost[] = {5, 7, 9, 1, 2, 4};
    auto end = cost + 6;
    std::inplace_merge(cost, cost, cost);
    std::inplace_merge(cost, cost, end);
    std::inplace_merge(cost, end, end);
    if (cost[0] != 5 || cost[5] != 4) return -1;
    std::inplace_merge(cost, cost + 3, end);
    if (!std::is_sorted(cost, end)) return -2;
    std::inplace_merge(cost, cost + 1, end);
    if (!std::is_sorted(cost, end)) return -3;

    int left[] = {5, 9, 7, 4, 3, 1};
    std::inplace_merge(left, left + 1, left + 6, std::greater<>{});
    if (!std::is_sorted(left, left + 6, std::greater<>{})) return -4;
    int right[] = {1, 2, 2, 4, 5, 2};
    std::inplace_merge(right, right + 5, right + 6);
    if (!std::is_sorted(right, right + 6)) return -5;
    int pair[] = {4, 1};
    std::inplace_merge(pair, pair + 1, pair + 2);
    return 100 * pair[0] + 10 * left[2] + right[3];
}
