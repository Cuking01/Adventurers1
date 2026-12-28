#include <cstddef>
#include <iterator>
#include <numeric>
#include <type_traits>

struct Weight {
    const int* p;
    constexpr operator int() const { return *p; }
};

struct EveryOther {
    using value_type = int;
    using reference = Weight;
    using pointer = void;
    using difference_type = std::ptrdiff_t;
    const int* p;

    constexpr Weight operator*() const { return {p}; }
    constexpr EveryOther& operator++() {
        p += 2;
        return *this;
    }
    constexpr EveryOther operator++(int) {
        auto old = *this;
        ++*this;
        return old;
    }
};
constexpr bool operator==(EveryOther a, EveryOther b) {
    return a.p == b.p;
}

int main() {
    int slots[] = {3, 30, 1, 10, 2, 20, 5, 50};
    EveryOther first{slots}, last{slots + 8};
    auto hp = std::reduce(first, last);
    static_assert(std::is_same_v<decltype(hp), int>);
    return 10 * hp + std::reduce(first, first, 5);
}
