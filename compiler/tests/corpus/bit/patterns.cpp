#include <bit>
#include <cmath>
#include <cstdint>

using U = std::uint64_t;

int main() {
    U state = 0x6caec6a9e18cf43dULL;
    U result = 1;
    for (int i = 0; i < 256; ++i) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        double x = std::bit_cast<double>(state);
        auto s = std::bit_cast<std::int64_t>(x);
        if (std::bit_cast<U>(x) != state || std::bit_cast<U>(s) != state) return -1;
        double y = std::copysign(x, i & 1 ? -0.0 : 0.0);
        if (std::signbit(y) != ((i & 1) != 0)) return -2;
        result = std::rotl(result, 17) ^ std::bit_cast<U>(y);
    }
    return int((result ^ (result >> 32)) & 0x7fffffffU);
}
