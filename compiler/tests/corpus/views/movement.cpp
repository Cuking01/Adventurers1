#include <array>
#include <iterator>
#include <ranges>
#include <span>
constexpr int consume() {
    int plan[] = {4, 1, 7, 2, 8};
    auto p = plan;
    auto end = plan + 5;
    if (std::ranges::advance(p, 3, end) != 0 || *p != 2) return -1;
    if (std::ranges::advance(p, 4, end) != 2 || p != end) return -2;
    auto remaining = std::ranges::advance(p, -9, plan);
    if (remaining != -4 || p != plan) return -3;
    auto q = std::ranges::next(plan, 7, end);
    if (q != end || std::ranges::prev(end, 8, plan) != plan) return -4;
    std::ranges::subrange window(plan + 1, end);
    auto restored = window.prev();
    if (restored.front() != 4 || restored.back() != 8) return -5;
    auto tail = window.next(2);
    if (tail[0] != 2 || !tail || !tail.next(100).empty()) return -6;
    return 10 * tail.front() + tail.back();
}
static_assert(consume() == 28);
int main() {
    return consume();
}
