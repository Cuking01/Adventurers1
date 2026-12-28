#include <cstddef>
#include <iterator>
#include <ranges>

struct Cursor {
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    using pointer = const int*;
    using reference = const int&;
    const int* p;
    constexpr const int& operator*() const { return *p; }
    constexpr Cursor& operator++() {
        p += 2;
        return *this;
    }
    constexpr Cursor operator++(int) {
        auto old = *this;
        ++*this;
        return old;
    }
};
constexpr bool operator==(Cursor a, Cursor b) {
    return a.p == b.p;
}
struct Stop {
    const int* end;
};
constexpr bool operator==(Cursor it, Stop last) {
    return it.p == last.end;
}

int main() {
    int queue[] = {4, 10, 6, 20, 8, 30, 1, 40};
    Cursor begin{queue};
    Stop end{queue + 8};
    auto it = std::ranges::next(begin, 2, end);
    if (*it != 8 || std::ranges::advance(it, 4, end) != 2) return -1;
    if (it != end || std::ranges::next(begin, end) != it) return -2;
    std::ranges::subrange part(begin, end);
    part.advance(2);
    if (part.front() != 8 || !part.next(3).empty()) return -3;
    Cursor second = std::next(begin);
    std::advance(second, 2);
    return 100 * std::distance(begin, it) + 10 * part.front() + *second;
}
