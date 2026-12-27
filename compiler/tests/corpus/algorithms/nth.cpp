#include <algorithm>

int main() {
    int scores[] = {9, 3, 6, 4, 9, 2, 8, 5, 3, 8, 7, 0, 3};
    const int sorted[] = {0, 2, 3, 3, 3, 4, 5, 6, 7, 8, 8, 9, 9};
    std::nth_element(scores, scores, scores);
    for (int k = 0; k <= 13; ++k) {
        int order[13]{};
        std::copy(scores, scores + 13, order);
        std::nth_element(order, order + k, order + 13);
        if (k != 13) {
            if (order[k] != sorted[k]) return -1;
            for (int i = 0; i < k; ++i)
                if (order[i] > order[k]) return -2;
            for (int i = k + 1; i < 13; ++i)
                if (order[i] < order[k]) return -3;
        }
        std::sort(order, order + 13);
        if (!std::equal(order, order + 13, sorted)) return -4;
    }
    std::nth_element(scores, scores + 3, scores + 13, [](int a, int b) { return a > b; });
    return scores[3];
}
