#include <algorithm>
struct Row { int key; };
int main() {
    Row a[] = {{2}, {3}, {3}};
    auto less = std::ranges::less{};
    auto eq = std::ranges::equal_to{};
    auto first = std::ranges::next_permutation(a, less, &Row::key);
    if (!first.found || first.in != a + 3 || a[0].key != 3) return -1;
    int keys[] = {2, 3, 3};
    if (!std::ranges::is_permutation(a, keys, eq, &Row::key)) return -2;
    if (!std::ranges::prev_permutation(a, less, &Row::key).found) return -3;
    if (std::ranges::prev_permutation(a, less, &Row::key).found) return -4;
    keys[2] = 4;
    if (std::ranges::is_permutation(a, keys, eq, &Row::key)) return -5;
    return a[0].key * 100 + a[1].key * 10 + a[2].key;
}
