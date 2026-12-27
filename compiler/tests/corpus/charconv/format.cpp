#include <charconv>
#include <cstdint>
#include <limits>
#include <string_view>

template <class T> bool writes(T value, int base, std::string_view expected) {
    char out[70]{};
    out[expected.size()] = '!';
    auto result = std::to_chars(out, out + expected.size(), value, base);
    if (result.ec != std::errc{} || result.ptr != out + expected.size() || *result.ptr != '!') return false;
    return std::string_view(out, expected.size()) == expected;
}
int main() {
    using S = std::numeric_limits<std::int64_t>;
    using U = std::numeric_limits<std::uint64_t>;
    if (!writes(0, 10, "0") || !writes(0u, 2, "0") || !writes(-31, 16, "-1f")) return -1;
    if (!writes(S::min(), 10, "-9223372036854775808") || !writes(S::max(), 10, "9223372036854775807"))
        return -2;
    if (!writes(U::max(), 10, "18446744073709551615") || !writes(U::max(), 16, "ffffffffffffffff")) return -3;
    if (!writes(U::max(), 36, "3w5e11264sgsf") || !writes(63, 8, "77")) return -4;
    return 1;
}
