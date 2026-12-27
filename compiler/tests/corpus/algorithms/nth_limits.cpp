#include <algorithm>

int main() {
    // Repeatedly choosing the middle key as pivot gives one-sided splits.
    int keys[] = {20, 15, 8, 23, 9, 13, 16, 18, 10, 21, 11, 17, 0, 1, 12, 2, 3, 22, 4, 5, 14, 6, 7, 19};
    std::nth_element(keys, keys + 18, keys + 24);
    if (keys[18] != 18) return -1;
    bool seen[24]{};
    for (int i = 0; i < 24; ++i) {
        int value = keys[i];
        if (value < 0 || value >= 24 || seen[value]) return -2;
        if ((i < 18) != (value < 18)) return -3;
        seen[value] = true;
    }
    std::fill(keys, keys + 24, 5);
    std::nth_element(keys, keys + 7, keys + 24);
    return std::count(keys, keys + 24, 5);
}
