using U = unsigned long long;
using S = long long;
S score(U n, U x) {
    return n ? S(U(score(n - 1, x + 3))) : S(x);
}
U strategy(U x, U n) {
    return U(score(n, x));
}

int main() {
    U hash = 0;
    for (U n = 0; n < 16; ++n)
        hash = hash * 7 + strategy(n * 37 + 3, n);
    return int(hash & 65535);
}
