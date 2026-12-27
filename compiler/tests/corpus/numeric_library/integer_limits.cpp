#include <cstdint>
#include <limits>

using S = std::int64_t;
using U = std::uint64_t;

static_assert(std::numeric_limits<S>::digits == 63);
static_assert(std::numeric_limits<U>::digits == 64);

int main() {
    if (!std::numeric_limits<S>::is_signed || !std::numeric_limits<S>::is_integer ||
        !std::numeric_limits<S>::is_exact) return -1;
    if (std::numeric_limits<U>::is_signed || !std::numeric_limits<U>::is_integer ||
        !std::numeric_limits<U>::is_exact) return -2;
    U high = static_cast<U>(1) << 63;
    S hi = std::numeric_limits<S>::max();
    S lo = std::numeric_limits<S>::min();
    if (static_cast<U>(hi) != high - 1 || lo != -hi - 1 || lo != std::numeric_limits<S>::lowest()) return -3;
    if (std::numeric_limits<U>::min() != 0 || std::numeric_limits<U>::lowest() != 0 ||
        std::numeric_limits<U>::max() != high + (high - 1)) return -4;
    if (std::numeric_limits<S>::epsilon() != 0 || std::numeric_limits<S>::infinity() != 0 ||
        std::numeric_limits<S>::quiet_NaN() != 0) return -5;
    if (std::numeric_limits<U>::epsilon() != 0 || std::numeric_limits<U>::infinity() != 0 ||
        std::numeric_limits<U>::quiet_NaN() != 0) return -6;
    return static_cast<int>(hi >> 52) + static_cast<int>(std::numeric_limits<U>::max() >> 52);
}
