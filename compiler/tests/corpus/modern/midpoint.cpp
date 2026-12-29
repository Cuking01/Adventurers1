#include <numeric>
#include <limits>
#include <cmath>

int main() {
    using L = std::numeric_limits<double>;
    const auto large = L::max();
    const auto tiny = L::denorm_min();
    if (std::midpoint(large, large) != large || std::midpoint(-large, -large) != -large) return -1;
    if (std::midpoint(-large, large) != 0.0 || std::midpoint(large, 0.0) != large * 0.5) return -2;
    if (std::midpoint(large, tiny) != large * 0.5 || std::midpoint(tiny, large) != large * 0.5) return -3;
    if (std::midpoint(tiny, tiny) != tiny || std::midpoint(3 * tiny, tiny) != 2 * tiny) return -4;
    if (!std::isinf(std::midpoint(large, L::infinity()))) return -5;
    if (!std::isnan(std::midpoint(-L::infinity(), L::infinity()))) return -6;
    if (!std::isnan(std::midpoint(L::quiet_NaN(), 1.0))) return -7;
    return std::midpoint(24.0, 60.0) == 42.0 ? 42 : -8;
}
