#include <cstddef>

namespace units {
constexpr int operator""_n(const char* text) {
    int count = 0;
    while (text[count])
        ++count;
    return 100 * count + text[0];
}
constexpr int operator""_n(const char* text, std::size_t size) {
    return size ? text[size - 1] : 0;
}
constexpr int operator""_n(char c) {
    return c + 1;
}
} // namespace units
using units::operator""_n;

static_assert(0123_n == 400 + '0');
static_assert(0b11'00_n == 700 + '0');
static_assert(.75_n == 300 + '.');
static_assert(12.5e-3_n == 700 + '1');
static_assert(0x1.fp+2_n == 800 + '0');
static_assert("025"_n == '5' && 'A'_n == 'B');
static_assert(184467440737095516169876543210_n == 3000 + '1');
static_assert(1E+98765_n == 800 + '1');

int main() {
    return 0XA'BC_n + 99999_n + 0.01_n;
}
