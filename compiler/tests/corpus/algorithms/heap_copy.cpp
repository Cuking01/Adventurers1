#include <algorithm>

struct Rating {
    int skill;
    int score;
};
int main() {
    const Rating scores[] = {{1, 5}, {2, 9}, {3, 1}, {4, 9}, {5, 6}};
    auto better = [](const Rating& a, const Rating& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.skill < b.skill;
    };
    Rating selected[3]{};
    auto end = std::partial_sort_copy(scores, scores + 5, selected, selected + 3, better);
    if (end != selected + 3 || !std::is_sorted(selected, end, better)) return -1;
    if (scores[0].skill != 1 || scores[4].score != 6) return -2;
    int code = 100 * selected[0].skill + 10 * selected[1].skill + selected[2].skill;
    const int costs[] = {9, 4, 8};
    double cheapest[4] = {-1, -1, -1, -1};
    if (std::partial_sort_copy(costs, costs, cheapest, cheapest + 4) != cheapest) return -3;
    if (std::partial_sort_copy(costs, costs + 3, cheapest, cheapest) != cheapest) return -4;
    auto stop = std::partial_sort_copy(costs, costs + 3, cheapest, cheapest + 4);
    if (stop != cheapest + 3 || cheapest[0] != 4 || cheapest[1] != 8 || cheapest[2] != 9) return -5;
    return code;
}
