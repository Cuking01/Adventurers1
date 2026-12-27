#include <bit>
#include <cstdint>

using U = std::uint64_t;
constexpr U high = U(1) << 63;
static_assert(std::bit_floor(U(0)) == 0);
static_assert(std::bit_ceil(U(0)) == 1);
static_assert(std::bit_floor(~U(0)) == high);
static_assert(std::bit_ceil(high - 1) == high);
static_assert(std::bit_ceil(high) == high);
#ifdef __ADVCC__
// Only the script library defines behavior when the next power would overflow.
static_assert(std::bit_ceil(high + 1) == 0);
static_assert(std::bit_ceil(~U(0)) == 0);
#endif

int main() {
    int count = 0;
    for (int bit = 0; bit < 64; ++bit) {
        U n = U(1) << bit;
        if (std::bit_floor(n) != n || std::bit_ceil(n) != n) return -1;
        if (std::bit_floor(n - 1) != n / 2) return -2;
        if (bit < 63 && std::bit_ceil(n + 1) != 2 * n) return -3;
        if (bit > 1 && std::bit_ceil(n - 1) != n) return -4;
        ++count;
    }
    return count;
}
