#include <bit>
#include <cmath>
#include <cstdint>

using U = std::uint64_t;

int main() {
    // Sweep every fractional precision around the transitions at 0.5 and 2^52.
    U state = 0xa5812f06e49b6c97ULL;
    U result = 0;
    for (int i = 0; i < 120; ++i) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        U exponent = U(1018 + i % 60) << 52;
        U bits = (state & 0x800fffffffffffffULL) | exponent;
        double value = std::bit_cast<double>(bits);
        result = std::rotl(result, 7) ^ std::bit_cast<U>(std::trunc(value));
        result = std::rotl(result, 7) ^ std::bit_cast<U>(std::floor(value));
        result = std::rotl(result, 7) ^ std::bit_cast<U>(std::ceil(value));
        result = std::rotl(result, 7) ^ std::bit_cast<U>(std::round(value));
    }
    return int((result ^ (result >> 32)) & 0x7fffffffU);
}
