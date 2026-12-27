#ifdef __ADVCC__
using Floating = double;
#else
using Floating = long double;
#endif

namespace units {
constexpr int operator""_ticks(unsigned long long seconds) {
    return int(seconds) * 40;
}
constexpr int operator""_ticks(Floating seconds) {
    return int(seconds * 40);
}
constexpr unsigned long long operator"" _bits(unsigned long long mask) {
    return mask;
}
} // namespace units

using units::operator""_bits;
static_assert(0xffff'ffff'ffff'ffff_bits == ~0ULL);
static_assert(18'446'744'073'709'551'615_bits == ~0ULL);
static_assert(0b10'01_bits == 011_bits && 0xff_bits == 255_bits);
static_assert(1_bits + 2UL == 3ULL && 1'000_bits == 1000U);

int main() {
    using namespace units;
    static_assert(.5_ticks == 20 && 1.25e1_ticks == 500);
    static_assert(0x1.8p-1_ticks == 30 && 3_ticks == 120);
    static_assert(-0.25_ticks == -10 && 2._ticks == 80);
    return 2_ticks + .125_ticks + 0x1.8p+1_ticks + units::operator""_ticks(3ULL);
}
