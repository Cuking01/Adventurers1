using U = unsigned long long;
U forecast(U fuel, U mode, U n, U x) {
    if (!n) return x;
    U later = forecast(fuel, mode, n - 1, x * 17);
    if (mode == 1) return (later + fuel) ^ x;
    if (mode == 2) return later * (x + fuel);
    return later + 3 * mode;
}
U strategy(U x, U y) {
    return forecast(13, 2, 8 + (y & 7), x);
}

int main() {
    U h = 0;
    for (U x = 123; x < 137; ++x)
        h = strategy(x, h ^ 456) + h * 13;
    return int(h & 65535);
}
