#include <charconv>
#include <cstdint>
#include <limits>
#include <string_view>
constexpr bool check() {
    char out[22]{};
    auto result = std::to_chars(out, out + 22, std::numeric_limits<std::int64_t>::min());
    if (result.ec != std::errc{} || result.ptr != out + 20) return false;
    if (std::string_view(out, result.ptr - out) != "-9223372036854775808") return false;
    std::int64_t value = 0;
    auto parsed = std::from_chars(out, result.ptr, value);
    return parsed.ec == std::errc{} && parsed.ptr == result.ptr &&
           value == std::numeric_limits<std::int64_t>::min();
}
static_assert(check());
int main() {
    return check();
}
