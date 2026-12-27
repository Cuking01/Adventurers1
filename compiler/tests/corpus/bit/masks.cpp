#include <bit>
#include <cstdint>

using U = std::uint64_t;

int main() {
    U state = 0xa938bd307bcef2d5ULL;
    U total = 0;
    for (int i = 0; i < 128; ++i) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        U sample = state >> (i % 64);
        U ceiling = std::bit_ceil(sample >> 1);
        U floor = std::bit_floor(sample);
        total = std::rotl(total, 7) ^ ceiling;
        total = std::rotl(total, 9) ^ floor;
        total += std::popcount(sample) + std::countl_zero(sample) * 67 +
                 std::countr_zero(sample) * 137;
    }
    return int((total ^ (total >> 32)) & 0x7fffffffU);
}
