#include <algorithm>

int main() {
    int levels[] = {1, 7, 5, 3, 4, 8, 6, 2, 9};
    int expected[] = {7, 5, 8, 6, 9, 1, 3, 4, 2};
    int limit = 5;
    auto ready = [limit](int x) { return x >= limit; };
    if (std::stable_partition(levels, levels, ready) != levels) return -1;
    auto split = std::stable_partition(levels, levels + 9, ready);
    if (split != levels + 5 || !std::equal(levels, levels + 9, expected)) return -2;
    if (std::stable_partition(levels, split, ready) != split) return -3;
    if (std::stable_partition(split, levels + 9, ready) != split) return -4;
    if (!std::equal(levels, levels + 9, expected)) return -5;
    return 10 * levels[0] + *split;
}
