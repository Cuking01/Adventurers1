using U = unsigned long long;
using Rate = U (*)(U, U);
U advance(U x, U n) {
    return (x * 31 + n) ^ (x >> 5);
}
U predict(Rate step, U n, U x) {
    if (!n) return x;
    return predict(step, n - 1, step(x, n));
}
U strategy(U x, U y) {
    return predict(advance, 1 + (y & 31), x);
}

int main() {
    U h = 3;
    for (U i = 0; i < 24; ++i)
        h = h * 13 + strategy(i * 37 + 1, h ^ (i + 123));
    return int(h & 65535);
}
