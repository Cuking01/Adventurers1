#include <charconv>
#include <cstdint>
#include <limits>
#include <string_view>

template <class T> bool reads(std::string_view text, T expected, int base) {
    T value = 0;
    auto parsed = std::from_chars(text.begin(), text.end(), value, base);
    return parsed.ec == std::errc{} && parsed.ptr == text.end() && value == expected;
}

int main() {
    using S = std::numeric_limits<std::int64_t>;
    using U = std::numeric_limits<std::uint64_t>;
    if (!reads("9223372036854775807", S::max(), 10) || !reads("-9223372036854775808", S::min(), 10))
        return -1;
    if (!reads("18446744073709551615", U::max(), 10)) return -2;
    if (!reads("7fFfFfFfFfFfFfFf", S::max(), 16) || !reads("-8000000000000000", S::min(), 16)) return -3;
    if (!reads("0000ffffffffffffffff", U::max(), 16)) return -4;
    if (!reads("3W5E11264SGSF", U::max(), 36)) return -5;
    return 1;
}
