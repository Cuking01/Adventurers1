#include <bit>
#include <cstdint>

using U = std::uint64_t;
using I = std::int64_t;

constexpr U roundtrip(U bits) {
    double x = std::bit_cast<double>(bits);
    I signedBits = std::bit_cast<I>(x);
    return std::bit_cast<U>(signedBits);
}

static_assert(roundtrip(0) == 0);
static_assert(roundtrip(1) == 1);
static_assert(roundtrip(0xfff0000000000000ULL) == 0xfff0000000000000ULL);
static_assert(roundtrip(0x7ff8123456789abcULL) == 0x7ff8123456789abcULL);
static_assert(std::bit_cast<U>(-0.0) == 0x8000000000000000ULL);
static_assert(std::bit_cast<I>(~U(0)) == -1);
static_assert(std::bit_cast<double>(0x3ff0000000000000ULL) == 1.0);

int main() {
    U next = 0x3fefffffffffffffULL;
    double one = std::bit_cast<double>(++next);
    if (next != 0x3ff0000000000000ULL) return -1;
    return int(one * 10) + int(std::bit_cast<U>(one) >> 52);
}
