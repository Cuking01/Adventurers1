#include <charconv>
#include <cstdint>
#include <limits>

int main() {
    using S = std::int64_t;
    using U = std::uint64_t;
    char bits[65]{};
    auto lo = std::numeric_limits<S>::min();
    auto high = std::numeric_limits<U>::max();
    auto output = std::to_chars(bits, bits + 65, lo, 2);
    if (output.ec != std::errc{} || output.ptr != bits + 65 || bits[0] != '-' || bits[1] != '1') return -1;
    for (int i = 2; i < 65; ++i)
        if (bits[i] != '0') return -2;
    S signed_value = 7;
    auto left = std::from_chars(bits, bits + 65, signed_value, 2);
    if (left.ec != std::errc{} || left.ptr != bits + 65 || signed_value != lo) return -3;
    auto full = std::to_chars(bits, bits + 64, high, 2);
    if (full.ec != std::errc{} || full.ptr != bits + 64) return -4;
    for (int i = 0; i < 64; ++i)
        if (bits[i] != '1') return -5;
    U unsigned_value = 0;
    auto right = std::from_chars(bits, bits + 64, unsigned_value, 2);
    if (right.ec != std::errc{} || right.ptr != bits + 64 || unsigned_value != high) return -6;
    bits[64] = '1';
    auto extra = std::from_chars(bits, bits + 65, unsigned_value, 2);
    return extra.ec == std::errc::result_out_of_range && extra.ptr == bits + 65 && unsigned_value == high;
}
