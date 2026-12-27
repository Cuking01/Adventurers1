#include <algorithm>

bool higher(int a, int b) { return a > b; }

int main() {
    int data[] = {5, 2, 5, 8};
    int* end = data + 4;
    std::sort(data, end);
    if (!std::binary_search(data, end, 2)) return -1;
    int low = std::lower_bound(data, end, 8) - data;
    std::stable_sort(data, end, higher);
    std::sort(data, end, higher);
    if (!std::binary_search(data, end, 2, higher)) return -2;
    int high = std::lower_bound(data, end, 8, higher) - data;
    std::stable_sort(data, end);
    return low * 100 + high * 10 + data[0];
}
