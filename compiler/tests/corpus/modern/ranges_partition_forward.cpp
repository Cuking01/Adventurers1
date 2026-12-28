#include <algorithm>
#include <cstddef>
#include <ranges>
struct Cursor {
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    int* p;
    int& operator*() const { return *p; }
    Cursor& operator++() {
        p += 2;
        return *this;
    }
    Cursor operator++(int) {
        auto previous = *this;
        ++*this;
        return previous;
    }
};
struct Stop {
    int* end;
};
bool operator==(Cursor a, Cursor b) {
    return a.p == b.p;
}
bool operator==(Cursor a, Stop stop) {
    return a.p == stop.end;
}

int main() {
    int slots[] = {4, 10, 3, 20, 1, 30, 2, 40, 5, 50};
    Cursor start{slots};
    Stop end{slots + 10};
    auto odd = [](int n) { return n % 2 == 1; };
    auto rejected = std::ranges::partition(start, end, odd);
    if (rejected.begin().p != slots + 6 || rejected.end() != end) return -1;
    if (!std::ranges::is_partitioned(start, end, odd)) return -2;
    if (std::ranges::partition_point(start, end, odd) != rejected.begin()) return -3;
    int mask = 0;
    for (int i = 0; i < 5; ++i) {
        if (slots[2 * i + 1] != 10 * (i + 1)) return -4;
        int value = slots[2 * i];
        if (value < 1 || value > 5) return -5;
        mask |= 1 << value;
    }
    return mask;
}
