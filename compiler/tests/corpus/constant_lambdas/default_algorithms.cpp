#include <algorithm>
#include <numeric>
constexpr int histogram() {
    int rolls[] = {4, 2, 3, 2, 1};
    std::sort(rolls, rolls + 5);
    int scores[5]{};
    std::partial_sum(rolls, rolls + 5, scores);
    auto end = std::upper_bound(scores, scores + 5, 5);
    return 100 * (end - scores) + scores[4];
}
static_assert(histogram() == 312);
int main() {
    return histogram();
}
