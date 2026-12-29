#include <algorithm>
#include <ranges>
struct Row { int n; };
int main() {
    Row r[] = {{1}, {3}, {3}, {3}, {1}, {3}, {3}};
    int pair[] = {3, 3};
    auto eq = std::ranges::equal_to{};
    auto first = std::ranges::search(r, pair, eq, &Row::n);
    auto last = std::ranges::find_end(r, pair, eq, &Row::n);
    if (first.begin() != r + 1 || last.begin() != r + 5 || last.end() != r + 7) return -1;
    if (std::ranges::find_first_of(r, pair, eq, &Row::n) != r + 1) return -2;
    if (std::ranges::adjacent_find(r, eq, &Row::n) != r + 1) return -3;
    auto three = std::ranges::search_n(r, 3, 3, eq, &Row::n);
    if (three.begin() != r + 1 || three.end() != r + 4) return -4;
    auto none = std::ranges::search_n(r, 4, 3, eq, &Row::n);
    if (none.begin() != r + 7 || !none.empty()) return -5;
    auto empty = std::ranges::find_end(r, r + 7, pair, pair, eq, &Row::n);
    if (empty.begin() != r + 7 || !empty.empty()) return -6;
    return static_cast<int>(last.begin() - first.begin());
}
