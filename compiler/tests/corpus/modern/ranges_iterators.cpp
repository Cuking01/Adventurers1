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
    return 100 * (first.p - data) + 10 * (extreme.p - data) + std::ranges::count(begin, end, 2);
}
