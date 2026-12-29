#include <algorithm>
#include <deque>

int main() {
    std::deque<int> cells;
    for (int i = 8; i != 20; ++i) cells.push_back(i);
    for (int i = 8; i != 0; --i) cells.push_front(i - 1);
    auto first = cells.begin() + 1;
    auto last = cells.end() - 1;
    // Rotate across the block boundary in six cycles, then restore
    // the original sequence through reverse iterators.
    if (std::rotate(first, first + 6, last) != first + 12) return -1;
    for (int i = 0; i < 18; ++i)
        if (cells[i + 1] != 1 + (i + 6) % 18) return -2;
    auto right = cells.rbegin() + 1;
    if (std::rotate(right, right + 6, cells.rend() - 1) != right + 12) return -3;
    for (int i = 0; i < 20; ++i)
        if (cells[i] != i) return -4;
    return 20;
}
