#include <algorithm>
#include <iterator>
#include <type_traits>
#include <vector>

struct Task { int id, hp; };
int main() {
    Task tasks[] = {{1, 0}, {2, 7}, {3, 0}, {4, 1}, {5, 8}};
    auto alive = [](int hp) { return hp > 0; };
    Task yes[5]{}, no[5]{};
    auto p = std::ranges::partition_copy(tasks, yes, no, alive, &Task::hp);
    if (p.in != tasks + 5 || p.out1 != yes + 3 || p.out2 != no + 2) return -1;
    if (yes[0].id != 2 || yes[1].id != 4 || yes[2].id != 5 || no[0].id != 1 || no[1].id != 3) return -2;
    int v[] = {1, 5, 4, 3}, first[4]{}, second[4]{};
    auto less = [](int n) { return n < 4; };
    auto q = std::ranges::partition_copy(v, v + 4, first, second, less);
    if (q.out1 != first + 2 || q.out2 != second + 2 || second[0] != 5 || second[1] != 4) return -3;
    std::vector<int> small;
    auto r = std::ranges::partition_copy(std::vector<int>{7, 8, 2}, std::back_inserter(small), second, less);
    static_assert(std::is_same_v<decltype(r.in), std::ranges::dangling>);
    return small.size() == 1 ? small[0] + second[0] + second[1] : -4;
}
