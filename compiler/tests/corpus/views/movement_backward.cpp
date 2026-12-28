#include <iterator>
#include <ranges>
struct Queue {
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    using pointer = const int*;
    using reference = const int&;
    const int* p;
    constexpr const int& operator*() const { return *p; }
    constexpr Queue& operator++() {
        ++p;
        return *this;
    }
    constexpr Queue operator++(int) {
        auto copy = *this;
        ++*this;
        return copy;
    }
    constexpr Queue& operator--() {
        --p;
        return *this;
    }
    constexpr Queue operator--(int) {
        auto copy = *this;
        --*this;
        return copy;
    }
};
constexpr bool operator==(Queue x, Queue y) {
    return x.p == y.p;
}
constexpr int run() {
    int ids[] = {6, 2, 4, 8};
    Queue start{ids};
    Queue finish{ids + 4};
    Queue pos = finish;
    auto remaining = std::ranges::advance(pos, -7, start);
    if (remaining != -3 || pos != start) return -1;
    if (*std::ranges::prev(finish, 2) != 4) return -2;
    auto middle = std::ranges::subrange(start, finish).next(2);
    return 100 * middle.front() + 10 * middle.prev().front() + middle.back();
}
static_assert(run() == 428);
int main() {
    return run();
}
