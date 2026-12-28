#include <cstddef>

constexpr int operator""_id(unsigned long long x) {
    return int(x) + 3;
}
constexpr int operator""_text(const char* s, std::size_t size) {
    return size ? s[0] : 0;
}

#if REJECT_CASE == 1
int operator""_invalid(int);
#elif REJECT_CASE == 2
int operator""_invalid(char*, std::size_t);
#elif REJECT_CASE == 3
int operator""_invalid(const char*, int);
#elif REJECT_CASE == 4
int operator""_raw(const char*);
template <char...> int operator""_raw();
#elif REJECT_CASE == 5
template <int... Digits> int operator""_raw() {
    return 0;
}
#elif REJECT_CASE == 6
struct Invalid {
    int operator""_member(unsigned long long);
};
#elif REJECT_CASE == 7
int operator""_invalid(char c = 'a');
#elif REJECT_CASE == 8
int operator"" reserved(unsigned long long);
#elif REJECT_CASE == 9
int missing = 2.0_id;
#elif REJECT_CASE == 10
int operator""_real(double);
int missing = 2_real;
#elif REJECT_CASE == 11
int missing = 'A'_id;
#elif REJECT_CASE == 12
int missing = "A"_id;
#elif REJECT_CASE == 13
int combined = 2ULL_id;
#elif REJECT_CASE == 14
int conflict = "a"_text
               "b"_id;
#elif REJECT_CASE == 15
int missing = 12_unknown;
#elif REJECT_CASE == 16
static_assert(true, "message"_text);
#elif REJECT_CASE == 17
int operator"x" _invalid(unsigned long long);
#elif REJECT_CASE == 18
int operator""_invalid;
#elif REJECT_CASE == 19
[[deprecated("x"_text)]] int missing = -1;
#elif REJECT_CASE == 20
template <char...> int operator""_raw();
int operator""_raw(const char*);
#elif REJECT_CASE == 21
template <char...> int operator""_raw(char);
#elif REJECT_CASE == 22
template <class...> int operator""_raw();
#elif REJECT_CASE == 23
template <auto...> int operator""_raw();
#elif REJECT_CASE == 24
struct Invalid {
    template <char...> int operator""_raw();
};
#elif REJECT_CASE == 25
int operator""_raw(const char*);
int malformed = 0b102_raw;
#elif REJECT_CASE == 26
template <char...> int operator""_raw();
int malformed = 0x1.fp+_raw;
#elif REJECT_CASE == 27
int operator""_raw(const char*);
int missing = "0123"_raw;
#elif REJECT_CASE == 28
template <char...> int operator""_raw();
int missing = '5'_raw;
#elif REJECT_CASE == 29
template <char...> int operator""_raw();
int tooLong =
    99999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999_raw;
#elif REJECT_CASE == 30
int operator""_id(const char*);
int overflow = 18446744073709551616_id;
#elif REJECT_CASE == 31
namespace one {
template <char...> int operator""_suffix();
}
namespace two {
int operator""_suffix(const char*);
}
using namespace one;
using namespace two;
int conflict = 42_suffix;
#elif REJECT_CASE == 32
template <char...> int operator""_raw();
int malformed = 0x1.p_raw;
#endif

int main() {
    return 5_id + "x"_text;
}
