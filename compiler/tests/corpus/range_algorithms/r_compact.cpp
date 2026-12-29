#include <algorithm>
#include <vector>
struct Row { int key; int id; };
int main() {
    std::vector<Row> a{{1, 3}, {2, 6}, {0, 2}, {2, 4}, {1, 7}};
    auto old = std::ranges::remove_if(a, [](int n) { return n == 0; }, &Row::key);
    a.erase(old.begin(), old.end());
    auto tail = std::ranges::unique(a, std::ranges::equal_to{}, &Row::key);
    a.erase(tail.begin(), tail.end());
    if (a.size() != 3 || a[1].id != 6) return -1;
    std::ranges::replace(a, 1, Row{4, 5}, &Row::key);
    return a[0].id + a[1].id + a[2].id;
}
