#include <algorithm>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <vector>

struct Source {
    using result_type = std::uint64_t;
    result_type state = 31;
    Source() = default;
    Source(const Source&) = delete;
    static constexpr result_type min() { return 4; }
    static constexpr result_type max() { return 35; }
    result_type operator()() {
        state = state * 6364136223846793005ULL + 1;
        return min() + (state >> 59);
    }
};
struct Stop {
    int* end = nullptr;
    bool operator==(int* p) const { return p == end; }
    bool operator!=(int* p) const { return p != end; }
};
bool operator==(int* p, Stop s) { return p == s.end; }
bool operator!=(int* p, Stop s) { return p != s.end; }

int main() {
    int a[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    Source engine;
    std::vector<int> selected;
    auto write = std::ranges::sample(a, Stop{a + 9}, std::back_inserter(selected), 4, engine);
    *write = 10;
    if (selected.size() != 5 || selected.back() != 10) return -1;
    for (int i = 1; i < 5; ++i) if (selected[i - 1] >= selected[i]) return -2;

    int b[4]{};
    auto odd = a | std::views::filter([](int n) { return n % 2 != 0; });
    if (std::ranges::sample(odd, b, 4, engine) != b + 4) return -3;
    for (int i = 0; i < 4; ++i) {
        if (!(b[i] % 2) || b[i] > 9 || (i && b[i - 1] >= b[i])) return -4;
    }
    if (std::ranges::sample(a, b, 0, Source{}) != b) return -5;
    return 42;
}
