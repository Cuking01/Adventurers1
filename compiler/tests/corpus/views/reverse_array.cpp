#include <algorithm>
#include <array>
#include <iterator>

constexpr int traverse() {
    std::array<int, 5> queue{2, 5, 1, 4, 8};
    auto it = queue.rbegin();
    auto prior = it++;
    if (prior.base() != queue.end() || it.base() != queue.end() - 1) return -1;
    if (it[-1] != 8 || it[2] != 5) return -2;
    *it = 6;
    auto middle = 2 + prior;
    if (middle - 1 != it || !(prior < it && middle > it)) return -3;
    if (middle <= it || prior >= it) return -4;
    auto next = std::next(it, 2);
    auto prev = std::prev(next, 1);
    if (prev != middle || next - it != 2) return -5;
    std::advance(it, 2);
    if (it != next || *it-- != 5) return -6;
    --it;
    if (*it != 6) return -7;
    auto end = queue.crend();
    return 100 * *it + 10 * std::distance(queue.crbegin(), end) + (end - middle);
}
static_assert(traverse() == 653);

int main() {
    std::array<int, 5> values{6, 7, 1, 3, 4};
    std::sort(values.rbegin(), values.rend());
    if (!std::is_sorted(values.crbegin(), values.crend())) return -8;
    return 100 * traverse() + 10 * values.front() + values.back();
}
