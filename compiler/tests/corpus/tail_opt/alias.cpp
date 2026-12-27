using U = unsigned long long;
using Weight = U (*)(U, U);
U step(U a, U n) {
    return a * 31 + n;
}
U score(U x, U n, Weight cb) {
    if (!n) return x;
    return score(cb(x, n), n - 1, cb);
}
U strategy(U x, U n) {
    return score(x, n, step);
}

int main() {
    U hash = 0;
    for (U n = 0; n < 16; ++n)
        hash = hash * 7 + strategy(n * 37 + 3, n);
    return int(hash & 65535);
}
