#define JOIN(a, b) a##b
namespace digits {
template <char... Chars> constexpr int operator"" _count() {
    return sizeof...(Chars);
}
template <char... Chars> constexpr int operator""_code() {
    int value = 0;
    ((value = (value * 67 + Chars) % 1009), ...);
    return value;
}
} // namespace digits
using namespace digits;

constexpr int code(const char* s) {
    int result = 0;
    while (*s)
        result = (result * 67 + *s++) % 1009;
    return result;
}
static_assert(0xA'7u == 167);
static_assert(0xA'7_code == code("0xA'7"));
static_assert(1.2e+03_code == code("1.2e+03"));
static_assert(0X1.ABP-2_code == code("0X1.ABP-2"));
static_assert(JOIN(0b1'110, _code) == code("0b1'110"));
static_assert(184467440737095516160_count == 21);
static_assert(1e-99999_count == 8);
int main() {
    return -0123_code + .8_code + 1'23'4_count;
}
