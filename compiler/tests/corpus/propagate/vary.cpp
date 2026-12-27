using U = unsigned long long;
using Rate = U (*)(U, U);
U score(U x, U y) {
    return x * 23 + y * 17;
}
U score2(U x, U y) {
    return x * 5 + 7 * y;
}
Rate slot = score;
U pick(Rate rate, U key, U x, U y) {
    U best = 0;
    for (U i = 0; i < 6; ++i) {
        U hp = (x >> (i * 8)) & 255;
        U cost = rate(hp, (y >> (i * 8)) & 255);
        if (key == 1)
            cost = (cost * 7) ^ (x + 31);
        else
            cost = cost * 17 + y;
        if (cost > best) best = cost;
    }
    return best;
}
U strategy(U x, U y) {
    U a = pick(score, 1, x, y);
    slot = (x & 1) ? score : score2;
    return a + pick(slot, 3, y, x);
}

int main() {
    U h = 0;
    for (U x = 123; x < 137; ++x)
        h = strategy(x, h ^ 456) + h * 13;
    return int(h & 65535);
}
