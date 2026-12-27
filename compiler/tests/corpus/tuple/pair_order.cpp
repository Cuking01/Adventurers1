#include <algorithm>
#include <utility>

int main() {
    std::pair<int, int> goals[] = {{2, 4}, {1, 5}, {1, 2}, {2, 3}};
    std::sort(goals, goals + 4);
    if (!(goals[0] < goals[1] && goals[1] <= goals[2] && goals[2] >= goals[0] && goals[3] > goals[2]))
        return -1;
    if (goals[0] != std::make_pair(1, 2) || !(goals[3] == std::pair{2, 4})) return -2;
    std::pair<int, int> zero;
    return zero.first + zero.second + 100 * goals[0].second + 10 * goals[1].second + goals[2].second;
}
