using U = unsigned long long;
U score(U x, U n) {
    return n ? ((n & 1) ? score(x ^ n, n - 1) : score(x + n, n - 1)) : x;
}
U strategy(U x, U n) {
    return score(x, n);
}

int main() {
    U hash = 0;
    for (U n = 0; n < 16; ++n)
        hash = hash * 7 + strategy(n * 37 + 3, n);
    return int(hash & 65535);
}
