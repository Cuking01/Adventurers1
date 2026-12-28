#include <algorithm>

struct Order {
    int priority;
    int id;
};
struct Higher {
    bool operator()(const Order& a, int key) const { return a.priority > key; }
    bool operator()(int key, const Order& a) const { return key > a.priority; }
};
int main() {
    Order queue[] = {{9, 1}, {6, 3}, {6, 5}, {6, 7}, {4, 8}};
    auto end = queue + 5;
    auto band = std::equal_range(queue, end, 6, Higher{});
    if (band.first != queue + 1 || band.second != queue + 4) return -1;
    auto gap = std::equal_range(queue, end, 7, Higher{});
    if (gap.first != queue + 1 || gap.second != gap.first) return -2;
    int sorted[] = {2, 2, 4, 7, 7};
    auto a = std::equal_range(sorted, sorted + 5, 2);
    auto b = std::equal_range(sorted, sorted + 5, 7);
    auto none = std::equal_range(sorted, sorted, 2);
    if (none.first != sorted || none.second != sorted) return -3;
    if (a.first != sorted || a.second != sorted + 2 || b.first != sorted + 3 || b.second != sorted + 5)
        return -4;
    int score = 0;
    for (auto it = band.first; it != band.second; ++it)
        score = 10 * score + it->id;
    return score;
}
