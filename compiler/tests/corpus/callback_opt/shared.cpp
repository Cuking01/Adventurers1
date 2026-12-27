using U = unsigned long long;
using Rate = U (*)(U, U);
U bias = 3;
U score(U x, U y) {
    return x * bias + y;
}
Rate saved = score;
U choose(Rate rate, U x, U y) {
    U best = 0;
    for (U i = 0; i < 5; ++i) {
        U hp = x >> (i * 8) & 255;
        U armor = y >> (i * 8) & 127;
        bias = (bias + i) ^ x;
        U cost = rate(hp, armor);
        if (cost > best)
            best = cost + hp;
        else
            best ^= hp;
    }
    return best;
}
U strategy(U x, U y) {
    U first = choose(score, x, y);
    U second = choose(score, y, x);
    return saved == score ? first + second : 0;
}

int main() {
    U h = 3;
    for (U i = 0; i < 24; ++i)
        h = h * 13 + strategy(i * 37 + 1, h ^ (i + 123));
    return int(h & 65535);
}
