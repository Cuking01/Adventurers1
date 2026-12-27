using U = unsigned long long;
struct Pair {
    U weight;
    U seed;
};
U mix(const Pair& p, U n) {
    return p.weight * p.seed + n;
}
U score(U x, U n) {
    if (!n) return x;
    Pair pair{31, x};
    return score(mix(pair, n), n - 1);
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
