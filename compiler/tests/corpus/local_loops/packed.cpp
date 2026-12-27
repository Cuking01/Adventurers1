using U = unsigned long long;

U strategy(U x, U y) {
    U hp[5]{}, armor[5]{};
    U sum = 0;
    for (U i = 0; i < 5; ++i) {
        hp[i] = (x >> (i * 8)) & 255;
        armor[i] = (y >> (i * 8)) & 255;
    }
    for (U i = 0; i < 5; ++i)
        sum += hp[i] * (100 + armor[i]);
    return sum;
}

int main() {
    U hash = ~0ULL;
    for (U i = 0; i < 32; ++i)
        hash = hash * 17 + strategy(hash, i * (i & 1));
    return int(hash & 65535ULL);
}
