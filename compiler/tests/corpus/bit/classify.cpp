#include <bit>
#include <cmath>
#include <cstdint>

using U = std::uint64_t;
constexpr U sign = U(1) << 63;

int main() {
    U encodings[] = {0, 1, 0x000fffffffffffffULL, 0x0010000000000000ULL,
                     0x3ff0000000000000ULL, 0x7fefffffffffffffULL, 0x7ff0000000000000ULL,
                     0x7ff8000000000011ULL, 0x7ff0000000000001ULL};
    int count = 0;
    for (U raw : encodings) {
        double positive = std::bit_cast<double>(raw);
        double negative = std::bit_cast<double>(raw | sign);
        if (std::signbit(positive) || !std::signbit(negative)) return -1;
        if (std::bit_cast<U>(std::copysign(positive, -0.0)) != (raw | sign)) return -2;
        if (std::bit_cast<U>(std::copysign(negative, 0.0)) != raw) return -3;
        U exponent = raw >> 52;
        if (std::isnormal(negative) != (exponent != 0 && exponent != 2047)) return -4;
        if (std::isfinite(positive) != (exponent != 2047)) return -5;
        if (std::isinf(positive) != (raw == 0x7ff0000000000000ULL)) return -6;
        if (std::isnan(negative) != (raw > 0x7ff0000000000000ULL)) return -7;
        count += std::isnormal(positive);
    }
    return count;
}
