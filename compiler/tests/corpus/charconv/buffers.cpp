#include <charconv>
#include <cstdint>
#include <limits>

template <class T> bool shortBuffer(T value, int size) {
    char out[24]{};
    out[0] = '[';
    out[size + 1] = ']';
    auto result = std::to_chars(out + 1, out + size + 1, value);
    // The contents inside a failed output range are unspecified.
    return result.ec == std::errc::value_too_large && result.ptr == out + size + 1 && out[0] == '[' &&
           out[size + 1] == ']';
}
int main() {
    if (!shortBuffer(0, 0) || !shortBuffer(-1, 0) || !shortBuffer(-1, 1)) return -1;
    if (!shortBuffer(100, 2) || !shortBuffer(999u, 1)) return -2;
    if (!shortBuffer(std::numeric_limits<std::uint64_t>::max(), 19)) return -3;
    if (!shortBuffer(std::numeric_limits<std::int64_t>::min(), 19)) return -4;
    return 1;
}
