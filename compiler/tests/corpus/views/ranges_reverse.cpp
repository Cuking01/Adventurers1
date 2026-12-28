#include <algorithm>
#include <array>
#include <functional>
#include <ranges>

constexpr int find_last() {
    std::array<int, 4> keys{1, 4, 4, 7};
    auto first = std::ranges::rbegin(keys);
    auto last = std::ranges::rend(keys);
    auto view = std::ranges::subrange(first, last);
    if (std::ranges::distance(first, last) != 4 || view.size() != 4) return -1;
    auto pos = std::ranges::lower_bound(view, 4, std::ranges::greater{});
    if (*pos != 4 || pos.base() != keys.begin() + 3) return -2;
    auto group = std::ranges::equal_range(view, 4, std::ranges::greater{});
    if (group.size() != 2 || group.begin() != pos) return -3;
    auto end = std::ranges::crend(keys);
    auto read = std::ranges::crbegin(keys);
    if (*read != 7 || end - first != 4 || *std::ranges::cdata(keys) != 1) return -4;
    return 10 * (pos.base() - keys.begin() - 1) + std::ranges::ssize(group);
}
static_assert(find_last() == 22);

int main() {
    int queue[] = {8, 5, 2, 1};
    std::ranges::subrange part(queue + 1, queue + 3);
    auto it = std::ranges::rbegin(part);
    auto end = std::ranges::rend(part);
    if (it.base() != queue + 3 || std::ranges::distance(it, end) != 2) return -1;
    auto tail = std::ranges::crbegin(std::ranges::subrange(queue + 1, queue + 3));
    return 100 * find_last() + 10 * *it + *++tail;
}
