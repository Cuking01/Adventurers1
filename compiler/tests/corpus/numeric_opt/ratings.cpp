using U = unsigned long long;

U strategy(U x, U y) {
    U best = 0;
    for (U i = 0; i < 8; ++i) {
        U a = (x >> (i * 8)) & 255;
        U b = (y >> (i * 8)) & 255;
        U price = a > b ? a : b;
        if (price > best) best = price;
    }
    return best;
}

int main() {
    return int(strategy(0xff000000ULL, 0x123456789abcdef0ULL) + strategy(1, 42));
}
