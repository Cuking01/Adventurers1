#include <bit>
#include <cstdint>

using U = std::uint64_t;
static_assert(std::countl_one(~U(0)) == 64);
static_assert(std::countr_one(U(0)) == 0);

int main() {
    constexpr U one = 1;
    int sum = 0;
    for (int width = 0; width < 64; ++width) {
        U n = (one << width) - 1;
        if (std::countr_one(n) != width) return -1;
        U leading = std::rotr(n, width);
        if (std::countl_one(leading) != width) return -2;
        sum += std::popcount(leading);
    }
    return sum;
}
