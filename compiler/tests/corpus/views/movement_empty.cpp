#include <array>
#include <iterator>
#include <ranges>
#include <span>
constexpr int empty() {
    std::span<int> none;
    auto it = none.begin();
    auto left = std::ranges::advance(it, 7, none.end());
    if (left != 7 || it != none.begin()) return -1;
    if (std::ranges::prev(it, 3, none.begin()) != it) return -2;
    std::ranges::subrange range(none);
    if (range || !range.next(3).empty() || range.prev(0).begin() != it) return -3;
    return left;
}
static_assert(empty() == 7);
int main() {
    std::array<int, 5> queue{1, 2, 3, 4, 5};
    auto it = queue.rbegin();
    if (std::ranges::advance(it, 2, queue.rend()) != 0 || *it != 3) return -1;
    if (std::ranges::advance(it, -3, queue.rbegin()) != -1 || *it != 5) return -2;
    auto part = std::ranges::subrange(it, queue.rend());
    part.advance(2);
    if (part.front() != 3 || part[2] != 1 || part.size() != 3) return -3;
    auto next = std::ranges::next(part.begin());
    std::ranges::advance(it, queue.rend());
    if (it != queue.rend()) return -4;
    return 10 * empty() + *next;
}
