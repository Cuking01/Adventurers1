#include <algorithm>

int main() {
    int scores[] = {9, 3, 6, 4, 9, 2, 8, 5, 3, 8};
    const int sorted[] = {9, 9, 8, 8, 6, 5, 4, 3, 3, 2};
    auto higher = [](int a, int b) { return a > b; };
    for (int k = 0; k <= 10; ++k) {
        int best[10]{};
        std::copy(scores, scores + 10, best);
        std::partial_sort(best, best + k, best + 10, higher);
        if (!std::equal(best, best + k, sorted)) return -1;
        // The suffix is only constrained by membership.
        std::sort(best + k, best + 10, higher);
        if (!std::equal(best, best + 10, sorted)) return -2;
    }
    std::partial_sort(scores, scores, scores);
    std::partial_sort(scores, scores + 3, scores + 10);
    return 100 * scores[0] + 10 * scores[1] + scores[2];
}
