#include <algorithm>

int main() {
    int levels[] = {1, 7, 5, 3, 4, 8, 6, 2};
    int limit = 5;
    auto ready = [limit](int x) { return x >= limit; };
    if (std::is_partitioned(levels, levels + 8, ready)) return -1;
    int active[4]{};
    int waiting[4]{};
    auto ends = std::partition_copy(levels, levels + 8, active, waiting, ready);
    if (ends.first != active + 4 || ends.second != waiting + 4) return -2;
    int expected[] = {7, 5, 8, 6, 1, 3, 4, 2};
    if (!std::equal(active, active + 4, expected) || !std::equal(waiting, waiting + 4, expected + 4))
        return -3;

    auto split = std::partition(levels, levels + 8, ready);
    if (split != levels + 4 || !std::is_partitioned(levels, levels + 8, ready)) return -4;
    if (std::partition_point(levels, levels + 8, ready) != split) return -5;
    if (std::partition(levels, levels, ready) != levels) return -6;
    if (std::partition_point(levels, split, ready) != split ||
        std::partition_point(split, levels + 8, ready) != split)
        return -7;
    for (int i = 1; i <= 8; ++i)
        if (std::count(levels, levels + 8, i) != 1) return -8;
    return split - levels;
}
