using U = unsigned long long;

U blend(U x, U y) {
    // 6*k fits in a word. 6*(k+1) wraps. 4*(1ULL<<62) even aliases zero.
    U k = ~0ULL / 6;
    for (U i = 0; i < 6; ++i)
        x ^= y >> ((i * k) & 63);
    for (U i = 0; i < 6; ++i)
        x ^= y >> ((i * (k + 1)) & 63);
    for (U i = 0; i < 8; ++i)
        x = x * 7 + ((i << 62) ^ y);
    if (x & 1) {
        for (int i = 0; i < 8; ++i)
            y ^= x >> (i << 3);
    }
    int last = 0;
    for (; last < 7; ++last)
        x = (x ^ y) * 13;
    return x + last;
}

int main() {
    U mixed = 0;
    for (U i = 0; i < 16; ++i)
        mixed += blend(i * 211, mixed ^ (i + 5));
    return int(mixed & 65535ULL);
}
