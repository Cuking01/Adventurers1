#include <limits>

static_assert(std::numeric_limits<double>::digits == 53);
static_assert(std::numeric_limits<double>::epsilon() * 4503599627370496.0 == 1.0);

int main() {
    if (!std::numeric_limits<double>::is_signed || std::numeric_limits<double>::is_integer ||
        std::numeric_limits<double>::is_exact) return -1;
    double small = std::numeric_limits<double>::min();
    double large = std::numeric_limits<double>::max();
    if (small != 2.2250738585072014e-308 || large != 1.7976931348623157e308) return -2;
    if (std::numeric_limits<double>::lowest() != -large) return -3;
    return std::numeric_limits<double>::digits;
}
