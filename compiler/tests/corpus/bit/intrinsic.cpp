#ifdef __ADVCC__
#define BITS_TO(T, x) __adv_bit_cast(T{}, x)
#else
#define BITS_TO(T, x) __builtin_bit_cast(T, x)
#endif

using U = unsigned long long;
constexpr U sign = 1ULL << 63;
static_assert(BITS_TO(U, -0.0) == sign);
static_assert(BITS_TO(double, 0x3ff0000000000000ULL) == 1.0);
static_assert(BITS_TO(U, BITS_TO(double, 0x7ff8030000000073ULL)) == 0x7ff8030000000073ULL);

int main() {
    U words[] = {sign, 1, 0x7ff0000000000000ULL, 0x7ff8000000000042ULL};
    int i = 0;
    while (i < 4) {
        U before = words[i];
        double number = BITS_TO(double, words[i++]);
        if (BITS_TO(U, number) != before) return -1;
    }
    return i + int(BITS_TO(U, 1.0) >> 52);
}
