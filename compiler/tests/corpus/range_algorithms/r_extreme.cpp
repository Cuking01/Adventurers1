#include <algorithm>
#include <vector>
struct Item { int key; int index; };
int main() {
    Item a[] = {{5, 1}, {2, 2}, {5, 3}, {2, 4}};
    auto less = std::ranges::less{};
    auto lo = std::ranges::min(a, less, &Item::key);
    auto hi = std::ranges::max(a, less, &Item::key);
    auto ends = std::ranges::minmax(a, less, &Item::key);
    if (lo.index != 2 || hi.index != 1 || ends.min.index != 2 || ends.max.index != 3) return -1;
    int x = 3, y = 3;
    auto refs = std::ranges::minmax(x, y);
    if (&refs.min != &x || &refs.max != &y) return -2;
    if (&std::ranges::max(x, y) != &x) return -3;
    auto scores = std::ranges::minmax(std::vector<int>{2, 8, 5});
    auto sum = std::ranges::min({9, 7, 5}) + std::ranges::max({1, 4, 2});
    return sum + scores.min + scores.max + std::ranges::clamp(9, 1, 6);
}
