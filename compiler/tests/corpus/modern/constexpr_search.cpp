#include <algorithm>

constexpr int check() {
    int events[] = {2, 3, 2, 3, 2, 2, 2, 7};
    int combo[] = {2, 3, 2};
    auto end = events + 8;
    if (std::adjacent_find(events, end) != events + 4) return -1;
    if (std::find_first_of(events, end, combo + 1, combo + 2) != events + 1) return -2;
    if (std::search(events, end, combo, combo + 3) != events) return -3;
    if (std::find_end(events, end, combo, combo + 3) != events + 2) return -4;
    if (std::search_n(events, end, 3, 2) != events + 4) return -5;
    auto diff = std::mismatch(events, end, combo, combo + 3);
    if (diff.first != events + 3 || diff.second != combo + 3) return -6;
    const int sorted[] = {3, 4, 4, 4, 7};
    auto part = std::equal_range(sorted, sorted + 5, 4);
    return part.second - part.first;
}
static_assert(check() == 3);
int main() {
    return check();
}
