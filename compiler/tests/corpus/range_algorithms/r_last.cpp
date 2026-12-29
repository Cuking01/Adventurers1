#include <algorithm>
struct Item { int key; };
int main() {
    Item rows[] = {{1}, {3}, {3}, {2}, {9}};
    auto low = [](int x) { return x < 3; };
#if defined(__ADV_RANGE_SEARCH_23)
    auto last = std::ranges::find_last(rows, 3, &Item::key);
    auto match = std::ranges::find_last_if(rows, low, &Item::key);
    auto other = std::ranges::find_last_if_not(rows, low, &Item::key);
    if (last.end() != rows + 5 || !std::ranges::find_last(rows, 7, &Item::key).empty()) return -1;
    return int(last.begin() - rows) * 100 + int(match.begin() - rows) * 10 + int(other.begin() - rows);
#else
    int last = 5, match = 5, other = 5;
    for (int i = 0; i < 5; ++i) {
        if (rows[i].key == 3) last = i;
        if (low(rows[i].key)) match = i;
        else other = i;
    }
    return last * 100 + match * 10 + other;
#endif
}
