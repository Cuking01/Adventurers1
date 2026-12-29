#include <bit>
#include <cmath>
#include <cstdint>

using U = std::uint64_t;

#ifdef __ADVCC__
static_assert(std::fmod(6.5, 4.0) == 2.5);
static_assert(std::fmod(0x1p64, 3.0) == 1.0);
static_assert(std::fmod(-0x1p81, -3.0) == -2.0);
static_assert(std::signbit(std::fmod(-20.0, 5.0)));
static_assert(std::bit_cast<U>(std::fmod(1.0, -0.0)) == 0x7ff8000000000000ULL);
#endif

int main() {
    double tiny = std::bit_cast<double>(U(1));
    double infinity = std::bit_cast<double>(0x7ff0000000000000ULL);
    double huge = 0x1.fffffffffffffp1023;
    if (std::fmod(huge, 3 * tiny) != 2 * tiny) return -1;
    if (std::fmod(-huge, -3.0) != -2.0) return -2;
    if (std::fmod(0x1.fffffffffffffp63, 3.0) != 2.0) return -3;
    if (std::fmod(1.0, -infinity) != 1.0) return -4;
    if (std::bit_cast<U>(std::fmod(-0.0, 1.0)) != (U(1) << 63)) return -5;
    if (std::bit_cast<U>(std::fmod(-tiny, -tiny)) != (U(1) << 63)) return -6;
    if (!std::isnan(std::fmod(infinity, 3.0))) return -7;
    if (!std::isnan(std::fmod(1.0, 0.0))) return -8;
    if (std::fmod(6.5, -4.0) != 2.5) return -9;
    if (std::fmod(-5.5, 1.25) != -0.5) return -10;
    return 42;
}
