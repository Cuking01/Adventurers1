#include <algorithm>

bool greater(int a, int b) { return a > b; }

int main() {
    int x = 4;
    int y = 4;
    if (&std::min(x, y) != &x || &std::max(x, y) != &x) return -1;
    int a[] = {4, 2, 3, 8, 2, 8};
    int high = std::min_element(a, a + 6, greater) - a;
    int low = std::max_element(a, a + 6, greater) - a;
    int in = std::clamp(x, 0, 5);
    int under = std::clamp(-9, 1, 5);
    int over = std::clamp(20, 5, 0, greater);
    return high * 1000000 + low * 100000 + in * 10000 + under * 1000 + over * 100
         + 10 * std::min(7, 2, greater) + std::max(9, 3, greater);
}
