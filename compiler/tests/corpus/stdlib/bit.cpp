#include <bit>
#include <cstdint>

int main() {
    std::uint64_t one = 1;
    std::uint64_t high = one << 63;
    std::uint64_t mask = high | 0b101100U;
    std::uint64_t zero = 0;
    if (std::rotl(mask, 1) != 89 || std::rotr(mask, -65) != 89) return -1;
    if (std::rotl(one, -1) != high || std::rotr(high, 64) != high) return -2;
    if (std::countr_zero(zero) != 64 || std::countl_zero(zero) != 64) return -3;
    if (std::has_single_bit(mask) || !std::has_single_bit(high)) return -4;
    return std::popcount(mask) * 10000 + std::countr_zero(mask) * 100
         + static_cast<int>(std::bit_width(mask));
}
