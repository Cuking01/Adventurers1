#include <algorithm>
#include <vector>
struct Item { int key; };
int main() {
    Item a[] = {{2}, {3}, {5}}, b[] = {{2}, {3}, {6}};
    auto same = std::ranges::equal_to{};
    auto less = std::ranges::less{};
    auto m = std::ranges::mismatch(a, b, same, &Item::key, &Item::key);
    if (m.in1 != a + 2 || m.in2 != b + 2) return -1;
    if (!std::ranges::lexicographical_compare(a, b, less, &Item::key, &Item::key)) return -2;
    if (std::ranges::equal(a, b, same, &Item::key, &Item::key)) return -3;
    if (!std::ranges::equal(a, a + 2, b, b + 2, same, &Item::key, &Item::key)) return -4;
    std::vector<int> common{2, 3};
    auto partial = std::ranges::mismatch(a, common, same, &Item::key);
    return partial.in1->key + static_cast<int>(partial.in2 - common.begin());
}
