#include <algorithm>

int main() {
    const int scores[] = {6, 1, 1, 2, 6, 5, 6};
    auto empty = std::minmax_element(scores, scores);
    if (empty.first != scores || empty.second != scores) return -1;
    auto single = std::minmax_element(scores, scores + 1);
    if (single.first != scores || single.second != scores) return -2;
    auto best = std::minmax_element(scores, scores + 7);
    if (best.first != scores + 1 || best.second != scores + 6) return -3;
    auto descending = [](int a, int b) { return a > b; };
    auto reversed = std::minmax_element(scores, scores + 6, descending);
    if (reversed.first != scores || reversed.second != scores + 2) return -4;
    if (!std::is_sorted(scores, scores) || !std::is_sorted(scores + 1, scores + 5)) return -5;
    if (std::is_sorted(scores, scores + 7) || std::is_sorted_until(scores, scores + 7) != scores + 1)
        return -6;
    if (!std::is_sorted(scores, scores + 3, descending)) return -7;
    if (std::is_sorted_until(scores, scores + 7, descending) != scores + 3) return -8;
    return *best.second - *best.first;
}
