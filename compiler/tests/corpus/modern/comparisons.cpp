#include <cstdint>
#include <utility>
using S = std::int64_t;
using U = std::uint64_t;
constexpr U top = 0xffffffffffffffffULL;
constexpr S hi = 9223372036854775807LL;
constexpr S lo = -hi - 1;
static_assert(std::cmp_less(-1, 0u) && !std::cmp_equal(-1, top));
static_assert(std::cmp_less(lo, hi) && std::cmp_less(hi, top));
static_assert(std::cmp_greater(top, lo) && std::cmp_not_equal(lo, top));
static_assert(std::cmp_less_equal(hi, U(hi)) && std::cmp_greater_equal(U(hi), hi));
static_assert(!std::in_range<S>(top) && std::in_range<S>(U(hi)));
static_assert(!std::in_range<U>(lo) && !std::in_range<U>(-1) && std::in_range<U>(hi));
static_assert(std::in_range<U>(top) && std::in_range<S>(lo));

int main() {
    S ids[] = {lo, -1, 0, 1, hi};
    U slots[] = {0, 1, 2, U(hi), U(hi) + 1, top};
    int result = 0;
    for (auto id : ids)
        for (auto slot : slots) {
            result = (result * 11 + std::cmp_less(id, slot) + 2 * std::cmp_equal(slot, id) +
                      4 * std::cmp_greater_equal(id, slot) + 8 * std::in_range<S>(slot)) %
                     10007;
        }
    return result;
}
