using U = unsigned long long;
U step(U x, U n) {
    return x * 31 + n;
}
U score(U n, U a) {
    return n ? score(n - 1, step(a, n)) : a;
}
U strategy(U x, U n) {
    return score(n, x);
}

int main() {
    U hash = 0;
    for (U n = 0; n < 16; ++n)
        hash = hash * 7 + strategy(n * 37 + 3, n);
    return int(hash & 65535);
}
