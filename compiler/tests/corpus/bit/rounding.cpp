#include <bit>
#include <cmath>
#include <cstdint>

using U = std::uint64_t;

bool same(double a, double b) { return std::bit_cast<U>(a) == std::bit_cast<U>(b); }

bool check(double x, double chopped, double down, double up, double nearest) {
    return same(std::trunc(x), chopped) && same(std::floor(x), down) &&
           same(std::ceil(x), up) && same(std::round(x), nearest);
}

int main() {
    double tiny = std::bit_cast<double>(U(1));
    double huge = 0x1p+52;
    double inf = std::bit_cast<double>(0x7ff0000000000000ULL);
    if (!check(-0.0, -0.0, -0.0, -0.0, -0.0)) return -1;
    if (!check(tiny, 0.0, 0.0, 1.0, 0.0)) return -2;
    if (!check(-tiny, -0.0, -1.0, -0.0, -0.0)) return -3;
    if (!check(0x1.fffffffffffffp-2, 0.0, 0.0, 1.0, 0.0)) return -4;
    if (!check(-0x1.fffffffffffffp-2, -0.0, -1.0, -0.0, -0.0)) return -5;
    if (!check(0.5, 0.0, 0.0, 1.0, 1.0)) return -6;
    if (!check(-0.5, -0.0, -1.0, -0.0, -1.0)) return -7;
    if (!check(0x1.0000000000001p-1, 0.0, 0.0, 1.0, 1.0)) return -8;
    if (!check(-1.5, -1.0, -2.0, -1.0, -2.0)) return -9;
    if (!check(2.5, 2.0, 2.0, 3.0, 3.0)) return -10;
    if (!check(huge - 0.5, huge - 1, huge - 1, huge, huge)) return -11;
    if (!check(huge, huge, huge, huge, huge)) return -12;
    if (!check(-inf, -inf, -inf, -inf, -inf)) return -13;
    return 13;
}
