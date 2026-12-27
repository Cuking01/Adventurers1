using U = unsigned long long;

U strategy(U x, U y) {
    U p = (x + 0x8000000000000001ULL) * 0xfffffffffffffffbULL;
    U q = (y - 0x90000001ULL) * 0x100000001ULL;
    U sum = (p >> (y & 63)) ^ (q << (x & 63));
    U common = sum * 37ULL;
    return (common + p) ^ (q + common);
}

int main() {
    U hash = 0;
    for (U i = 0; i < 64; ++i)
        hash = strategy(hash, ~i);
    return int(hash & 65535);
}
