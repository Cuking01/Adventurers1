#include <bitset>

constexpr std::bitset<9> low(0x1234567ULL);
constexpr std::bitset<65> wide(0x8000000000000001ULL);
static_assert(wide.size() == 65);

int main() {
    std::bitset<64> full(~0ULL);
    std::bitset<130> multi = ~0ULL;
    if (full.to_ullong() != ~0ULL || !full.all()) return -1;
    if (multi.count() != 64 || multi.to_ullong() != ~0ULL) return -2;
    multi.set(129).reset(129);
    if ((multi >> 63).to_ullong() != 1) return -3;
    if (wide.to_ullong() != 0x8000000000000001ULL || wide[64] || !wide[63]) return -4;
    return static_cast<int>(low.to_ullong());
}
