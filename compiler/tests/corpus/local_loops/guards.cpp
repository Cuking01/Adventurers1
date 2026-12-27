using U = unsigned long long;

U strategy(U x, U y) {
    U a[5]{x, y, x - y, y - x, x * y};
    U sum = a[0];
    for (U i = 0; i < 5; ++i) {
        if (i == 0) continue;
        a[i] ^= a[i - 1] / i;
        sum += a[i];
    }
    return sum;
}

int main() {
    U hash = ~0ULL;
    for (U i = 0; i < 32; ++i)
        hash = hash * 17 + strategy(hash, i * (i & 1));
    return int(hash & 65535ULL);
}
