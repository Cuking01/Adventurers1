#include <algorithm>
constexpr int verify() {
    int values[] = {6, 2, 4, 8, 1, 9, 2};
    auto end = values + 7;
    std::make_heap(values, end - 2);
    std::push_heap(values, end - 1);
    std::push_heap(values, end);
    if (!std::is_heap(values, end)) return -1;
    std::pop_heap(values, end);
    if (values[6] != 9 || std::is_heap_until(values, end - 1) != end - 1) return -2;
    int best[3]{};
    if (std::partial_sort_copy(values, end, best, best + 3) != best + 3) return -3;
    std::sort_heap(values, end - 1);
    if (!std::is_sorted(values, end)) return -4;
    return 100 * best[0] + 10 * best[1] + best[2];
}
static_assert(verify() == 122);
int main() {
    return verify();
}
