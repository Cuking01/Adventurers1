#include <algorithm>

int main() {
    const int values[] = {1, 4, 4, 4, 7, 9};
    const int* last = values + 6;
    if (std::lower_bound(values, last, 0) != values) return -1;
    if (std::upper_bound(values, last, 9) != last) return -2;
    if (std::lower_bound(last, last, 3) != last || std::upper_bound(last, last, 3) != last) return -3;
    if (!std::binary_search(values, last, 9) || std::binary_search(values, last, 5)) return -4;
    if (std::binary_search(values, values, 4) || std::binary_search(values, last, 10)) return -5;
    int low = std::lower_bound(values, last, 4) - values;
    int high = std::upper_bound(values, last, 4) - values;
    int next = std::lower_bound(values, last, 6) - values;
    return low * 100 + high * 10 + next;
}
