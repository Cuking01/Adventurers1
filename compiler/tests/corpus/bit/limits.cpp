#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

using U = std::uint64_t;
using Limits = std::numeric_limits<double>;
constexpr U payload = 0xfff876543210abcdULL;
constexpr double nanValue = std::bit_cast<double>(payload);

#ifdef __ADVCC__
// The script's bit operations are constant-evaluable before host C++23 cmath.
static_assert(std::signbit(-0.0));
static_assert(std::isnormal(Limits::min()));
static_assert(std::round(0x1.fffffffffffffp-2) == 0.0);
static_assert(std::round(-0.5) == -1.0);
static_assert(std::bit_cast<U>(std::ceil(-0.25)) == 0x8000000000000000ULL);
static_assert(std::bit_cast<U>(std::trunc(nanValue)) == payload);
#endif

int main() {
    double values[] = {Limits::max(), Limits::lowest(), Limits::infinity(), -Limits::infinity()};
    for (double value : values) {
        if (std::floor(value) != value || std::ceil(value) != value) return -1;
        if (std::trunc(value) != value || std::round(value) != value) return -2;
    }
    if (!std::isnan(std::floor(nanValue)) || !std::isnan(std::ceil(nanValue))) return -3;
    if (!std::isnan(std::round(nanValue)) || !std::isnan(std::trunc(nanValue))) return -4;
    if (std::bit_cast<U>(std::copysign(nanValue, -0.0)) != payload) return -5;
    return 5;
}
