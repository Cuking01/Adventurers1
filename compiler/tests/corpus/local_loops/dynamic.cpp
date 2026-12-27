using U = unsigned long long;
U state = 3;

U strategy(U x, U y) {
    U a[5]{x, y, x - y, y - x, x * y};
    U* p = &a[state % 5];
    for (U i = 0; i < 5; ++i) {
        *p += a[i];
        if (i && a[i - 1] && x / a[i - 1] > 1) break;
        state ^= a[i] + i;
    }
    return state + *p;
}

int main() {
    U hash = ~0ULL;
    for (U i = 0; i < 32; ++i)
        hash = hash * 17 + strategy(hash, i * (i & 1));
    return int(hash & 65535ULL);
}
