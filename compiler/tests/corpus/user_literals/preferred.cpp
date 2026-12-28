namespace rates {
constexpr int operator""_v(const char* value) {
    return *value;
}
} // namespace rates
using rates::operator""_v;
namespace rates {
constexpr int operator""_v(unsigned long long n) {
    return int(n) + 10;
}
} // namespace rates
static_assert(25_v == '2');
static_assert(rates::operator""_v(25ULL) == 35);
namespace masks {
template <char...> constexpr int operator""_bits() {
    return 7;
}
constexpr int operator""_bits(unsigned long long value) {
    return int(value) - 1;
}
} // namespace masks
int main() {
    using namespace masks;
    using rates::operator""_v;
    static_assert(25_v == 35);
    static_assert(25.0_v == '2');
    static_assert(25_bits == 24 && 25.0_bits == 7);
    return 0xA_v + 1.50_v + 023_bits + .3_bits;
}
