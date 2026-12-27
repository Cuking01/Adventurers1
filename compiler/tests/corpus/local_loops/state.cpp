using U = unsigned long long;
U state = 0x8000000000000001ULL;

U strategy(U x, U y) {
    U a[5]{x, y, x * y, x ^ y, state};
    U* alias = a;
    for (U i = 0; i < 5; ++i) {
        // The middle pair is the same cell. The last two reads see earlier writes.
        alias[4 - i] += a[i];
        state = (state ^ a[4 - i]) * 33;
    }
    return state;
}

int main() {
    U hash = ~0ULL;
    for (U i = 0; i < 32; ++i)
        hash = hash * 17 + strategy(hash, i * (i & 1));
    return int(hash & 65535ULL);
}
