#include <algorithm>
#include <functional>
#include <numeric>

int values[32];
int phase;
int decide(int seed) {
    int op = phase++;
    if (!op) {
        auto after = std::ranges::iota(values, 1);
        return after.value;
    }
    auto add = std::plus<int>{};
    if (op == 1) {
        int sum = seed;
        for (int n : values) sum += n;
        return sum;
    }
    if (op == 2) return std::accumulate(values, values + 32, seed, add);
    if (op == 3) return std::ranges::fold_left(values, seed, add);
    if (op == 4) return std::ranges::fold_left_with_iter(values, seed, add).value;
    if (op == 5) return std::ranges::fold_right(values, seed, add);
    if (op == 6) return seed + *std::ranges::fold_left_first(values, add);
    return seed + *std::ranges::fold_right_last(values, add);
}
