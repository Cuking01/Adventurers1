#include <bit>
#include <cstdint>

using U = std::uint64_t;
using I = std::int64_t;
enum class Flag { first };
struct Record {
    U raw;
};

int main() {
    U data = 0xbff0000000000000ULL;
#if REJECT_CASE == 1
    return std::bit_cast<U*>(data) != nullptr;
#elif REJECT_CASE == 2
    return int(std::bit_cast<U>(&data));
#elif REJECT_CASE == 3
    return std::bit_cast<bool>(data);
#elif REJECT_CASE == 4
    return int(std::bit_cast<U>(false));
#elif REJECT_CASE == 5
    return int(std::bit_cast<U>('x'));
#elif REJECT_CASE == 6
    return int(std::bit_cast<U>(Flag::first));
#elif REJECT_CASE == 7
    return int(std::bit_cast<U>(Record{data}));
#elif REJECT_CASE == 8
    constexpr auto invalid = std::bit_cast<int*>(U(0));
    return invalid == nullptr;
#elif REJECT_CASE == 9
    return int(std::bit_cast<Flag>(data));
#elif REJECT_CASE == 10
    return int(std::bit_cast<char>(data));
#else
    I signedValue = std::bit_cast<I>(data);
    double value = std::bit_cast<double>(signedValue);
    if (std::bit_cast<U>(signedValue) != data || value != -1.0) return -1;
    return int(std::bit_cast<U>(value) >> 52);
#endif
}
