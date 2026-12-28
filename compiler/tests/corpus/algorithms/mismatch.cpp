#include <algorithm>

int main() {
    const int planned[] = {1, 3, 5, 8};
    int actual[] = {1, 3, 7, 8};
    auto partial = std::mismatch(planned, planned + 4, actual, actual + 1);
    if (partial.first != planned + 1 || partial.second != actual + 1) return -1;
    auto empty = std::mismatch(planned, planned, actual, actual + 4);
    if (empty.first != planned || empty.second != actual) return -2;
    auto changed = std::mismatch(planned, planned + 4, actual);
    if (changed.first != planned + 2 || changed.second != actual + 2) return -3;
    *changed.second = 6;
    const int tolerance = 1;
    auto same = [tolerance](int a, int b) { return a + tolerance >= b && b + tolerance >= a; };
    auto done = std::mismatch(planned, planned + 4, actual, same);
    if (done.first != planned + 4 || done.second != actual + 4) return -4;
    auto valid = std::mismatch(planned, planned + 4, actual, actual + 3, same);
    if (valid.first != planned + 3 || valid.second != actual + 3) return -5;
    return 10 * *changed.first + *changed.second;
}
