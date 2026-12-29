#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>

struct Input {
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    using iterator_category = std::input_iterator_tag;
    using pointer = const int*;
    using reference = const int&;
    const int** cursor;
    const int& operator*() const { return **cursor; }
    Input& operator++() { ++*cursor; return *this; }
    const int* operator++(int) { return (*cursor)++; }
    bool operator==(Input other) const { return *cursor == *other.cursor; }
    bool operator!=(Input other) const { return !(*this == other); }
};
struct Generator {
    using result_type = std::uint64_t;
    result_type seed = 7;
    static constexpr result_type min() { return 11; }
    static constexpr result_type max() { return 14; }
    result_type operator()() {
        seed = seed * 6364136223846793005ULL + 1;
        return min() + (seed >> 62);
    }
};

int main() {
    int source[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    const int* last = source + 10;
    Generator g;
    for (int n = 1; n <= 11; ++n) {
        int output[11] = {};
        const int* position = source;
        auto end = std::sample(Input{&position}, Input{&last}, output, n, g);
        if (position != last || end - output != (n < 10 ? n : 10)) return -1;
        int seen = 0;
        for (int* p = output; p != end; ++p) {
            if (*p < 0 || *p >= 10 || (seen & (1 << *p))) return -2;
            seen |= 1 << *p;
        }
        if (n > 10 && seen != 1023) return -3;
    }
    return 42;
}
