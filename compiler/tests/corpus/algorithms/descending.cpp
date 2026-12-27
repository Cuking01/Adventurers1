#include <algorithm>

int main() {
    int scores[] = {8, 2, 8, 5, 1, 9};
    int sign = -1;
    auto before = [sign](int a, int b) { return sign * a < sign * b; };
    std::sort(scores, scores + 6, before);
    if (std::binary_search(scores, scores + 6, 7, before)) return -1;
    if (!std::binary_search(scores, scores + 6, 1, before)) return -2;
    int first = std::lower_bound(scores, scores + 6, 8, before) - scores;
    int next = std::upper_bound(scores, scores + 6, 8, before) - scores;
    return first * 100 + next * 10 + scores[next];
}
