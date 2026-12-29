#include <algorithm>
#include <cstdint>

struct Engine {
    using result_type = std::uint64_t;
    result_type state = 31;
    int calls = 0;
    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return ~result_type{0}; }
    result_type operator()() {
        ++calls;
        return state = state * 6364136223846793005ULL + 1;
    }
};

int main() {
    int source[] = {1, 2, 3, 4, 5, 6, 7, 8};
    int result[9] = {};
    Engine g;
    std::shuffle(source, source, g);
    std::shuffle(source, source + 1, g);
    if (std::sample(source, source + 8, result, 0, g) != result) return -1;
    if (std::sample(source, source, result, 4, g) != result) return -2;
    if (std::sample(source, source + 8, result, 9, g) != result + 8) return -3;
    if (!std::equal(source, source + 8, result) || result[8]) return -4;
#ifdef __ADV_SAMPLE_ALGORITHMS
    if (g.calls) return -5;
#endif
    for (int n = 1; n < 8; ++n) {
        auto end = std::sample(source, source + 8, result, n, g);
        if (end - result != n) return -6;
        if (result[0] < 1 || result[n - 1] > 8) return -7;
        for (int i = 1; i < n; ++i) if (result[i] <= result[i - 1]) return -8;
    }
    int again[] = {1, 2, 3, 4, 5, 6, 7, 8};
    Engine other = g;
    std::shuffle(source, source + 8, g);
    std::shuffle(again, again + 8, other);
    if (!std::equal(source, source + 8, again) || g.state != other.state) return -9;
    std::sort(source, source + 8);
    for (int i = 0; i < 8; ++i) if (source[i] != i + 1) return -10;
    return 42;
}
