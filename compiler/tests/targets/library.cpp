// Each decision must construct the same objects in the fixed script pool,
// execute the view algorithm and recover the entire pool before returning.
#define ADVCC_HEAP_CELLS 12
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <new>
#include <span>
#include <type_traits>

struct Score {
    int base;
    template<class T> explicit Score(T n) : base(static_cast<int>(n)) {}
    template<class F> int sum(std::span<const int> hp, F f) const {
        int result = base;
        for (int n : hp) result += f(n);
        return result;
    }
};
static_assert(std::is_same_v<std::span<const int>::value_type, int>);

int roundIndex;
int decide(int x) {
    // Positive test inputs exercise subnormal arithmetic at runtime too.
    using Limits = std::numeric_limits<const double>;
    static_assert(Limits::denorm_min() == Limits::epsilon() * Limits::min());
    auto tiny = Limits::denorm_min() * x;
    if (std::bit_cast<std::uint64_t>(tiny) != static_cast<std::uint64_t>(x)) return -2;
    std::array<int, 4> values{x, x + 2, 1, 4};
    std::span<int, 4> all(values);
    auto middle = all.subspan<1, 2>();
    auto factor = [scale = ++roundIndex](auto hp) { return scale * hp; };
    auto best = std::min_element(all.begin(), all.end());
    auto scorer = new Score(*best);
    int total = scorer->sum(middle, factor);
    delete scorer;
    auto scratch = new int[3]{total, x, 0};
    int result = scratch[0];
    delete[] scratch;
#ifdef __ADVCC__
    if (__adv_heap::available() != ADVCC_HEAP_CELLS - 2) return -1;
#endif
    return result;
}
