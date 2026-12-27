#include <charconv>
#include <cstdint>
#include <string_view>

template <class T> bool overflow(std::string_view token, int base) {
    T value = 123;
    auto parsed = std::from_chars(token.begin(), token.end(), value, base);
    return parsed.ec == std::errc::result_out_of_range && parsed.ptr == token.end() - 1 && value == 123;
}
int main() {
    using S = std::int64_t;
    using U = std::uint64_t;
    if (!overflow<S>("9223372036854775808,", 10) || !overflow<S>("-9223372036854775809;", 10)) return -1;
    if (!overflow<U>("18446744073709551616!", 10)) return -2;
    if (!overflow<U>("ffffffffffffffffff000021b/", 16)) return -3;
    if (!overflow<S>("8000000000000000.", 16) || !overflow<S>("-08000000000000001!", 16)) return -4;
    if (!overflow<U>("3w5e11264sgsg;", 36)) return -5;
    if (!overflow<S>("9999999999999999999999999999999999999999999999999x", 10)) return -6;
    return 1;
}
