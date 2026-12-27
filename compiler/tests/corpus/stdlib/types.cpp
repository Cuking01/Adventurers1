#include <cstddef>
#include <cstdint>

int main() {
    std::int64_t high = 1;
    high <<= 42;
    std::uint64_t mask = 1;
    mask <<= 63;
    std::uint64_t wrapped = mask + mask;
    int a[5] = {4, 7, 3, 12, 9};
    std::size_t n = sizeof(a) / sizeof(a[0]);
    std::ptrdiff_t offset = (a + 1) - (a + n);
    if (wrapped != 0 || mask <= 1 || n != 5) return -1;
    return static_cast<int>(high >> 31) + static_cast<int>(offset);
}
