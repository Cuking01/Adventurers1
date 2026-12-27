#include <algorithm>
#include <array>
#include <numeric>

constexpr std::array<int, 4> scores{2, 4, 6, 8};

constexpr int run() {
    auto values = scores;
    int* next = values.data();
    next += 1;
    next[1] += 3;
    auto best = std::max_element(values.begin(), values.end());
    return *best * 10 + (best - values.data()) + std::accumulate(values.begin(), values.end(), 0);
}
static_assert(run() == 115);
static_assert(scores[2] == 6 && scores.data()[3] == 8);
int main() {
    return run();
}
