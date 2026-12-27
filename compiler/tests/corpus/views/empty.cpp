#include <span>
#include <iterator>

int main() {
    std::span<int> none;
    std::span<const int, 0> fixed;
    if (none.data() != nullptr || !none.empty() || !std::empty(fixed)) return -1;
    if (!none.first(0).empty() || !none.last(0).empty()) return -2;
    if (none.subspan(0).begin() != none.end()) return -3;

    int cells[] = {4, 7, 9};
    std::span<int> all(cells, cells + 3);
    std::span<int> start(cells, 0);
    auto end = all.subspan(all.size());
    if (!start.empty() || start.data() != all.data()) return -4;
    if (end.data() != cells + 3 || end.begin() != end.end()) return -5;
    if (all.last(0).data() != end.data()) return -6;
    return std::distance(all.begin(), all.end()) + std::ssize(end) + 1;
}
