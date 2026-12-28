#include <algorithm>
#include <cstddef>
#include <ranges>

struct Step {
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    const int* p;
    constexpr const int& operator*() const { return *p; }
    constexpr Step& operator++() {
        p += 2;
        return *this;
    }
    constexpr Step operator++(int) {
        Step old = *this;
        ++*this;
        return old;
    }
};
constexpr bool operator==(Step x, Step y) {
    return x.p == y.p;
}
struct Limit {
    const int* end;
};
constexpr bool operator==(Step it, Limit s) {
    return it.p == s.end;
}

int main() {
    int data[] = {7, 101, 2, 24, 9, 6, 2, 7};
    Step begin{data};
    Limit end{data + 8};
    auto first = std::ranges::find(begin, end, 2);
    auto extreme = std::ranges::max_element(begin, end);
    if (std::ranges::is_sorted_until(begin, end).p != data + 2) return -1;

    int keys[] = {2, 101, 4, 2, 4, 3, 7, 4};
    Step start{keys};
    Limit last{keys + 8};
    if (std::ranges::distance(start, last) != 4 || !std::ranges::is_sorted(start, last)) return -2;
    if (std::ranges::lower_bound(start, last, 4).p != keys + 2) return -3;
    if (std::ranges::upper_bound(start, last, 4).p != keys + 6) return -4;
    if (!std::ranges::binary_search(start, last, 4) || std::ranges::binary_search(start, last, 5)) return -5;
    std::ranges::subrange selected(start, last);
    auto group = std::ranges::equal_range(selected, 4);
    if (std::ranges::distance(group) != 2 || group.end().p != keys + 6) return -6;
    auto extrema = std::ranges::minmax_element(selected);
    if (extrema.min.p != keys || extrema.max.p != keys + 6) return -7;
    return 100 * (first.p - data) + 10 * (extreme.p - data) + std::ranges::count(begin, end, 2);
}
