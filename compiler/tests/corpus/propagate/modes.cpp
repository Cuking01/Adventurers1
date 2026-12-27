using U = unsigned long long;
U rate(U mode, U armor, U x, U y) {
    if (mode == 1) return (x + 7) * (y ^ 511) / (armor + 1);
    if (mode == 2) return (x ^ (x << 13)) + armor * y;
    if (mode == 3) return ((x >> 5) ^ (y * 73)) + armor;
    return x - (y * 500) / (armor + 1);
}
U strategy(U x, U y) {
    return rate(3, 12, x, y) + rate(3, 12, y, x);
}

int main() {
    U h = 0;
    for (U x = 123; x < 137; ++x)
        h = strategy(x, h ^ 456) + h * 13;
    return int(h & 65535);
}
