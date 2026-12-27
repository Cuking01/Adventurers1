#include <limits>

int main() {
    if (std::numeric_limits<bool>::is_signed || !std::numeric_limits<bool>::is_integer ||
        !std::numeric_limits<bool>::is_exact) return -1;
    if (std::numeric_limits<bool>::min() || std::numeric_limits<bool>::lowest() ||
        !std::numeric_limits<bool>::max()) return -2;
    if (std::numeric_limits<bool>::epsilon() || std::numeric_limits<bool>::infinity() ||
        std::numeric_limits<bool>::quiet_NaN()) return -3;
    return std::numeric_limits<bool>::digits;
}
