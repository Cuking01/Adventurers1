using U = unsigned long long;
struct Table {
    U weights[4];
    U key;
};
Table config = {{3, 5, 7, 11}, 13};
U score(const Table& table, U x) {
    U score = table.key;
    for (U i = 0; i < 4; ++i) {
        score = score * table.weights[i] + (x & 15);
        x >>= 4;
    }
    return score;
}
U strategy(U x, U y) {
    U a = score(config, x);
    config.key += x;
    config.weights[y & 3] ^= y;
    return a + score(config, y);
}

int main() {
    U h = 0;
    for (U x = 123; x < 137; ++x)
        h = strategy(x, h ^ 456) + h * 13;
    return int(h & 65535);
}
