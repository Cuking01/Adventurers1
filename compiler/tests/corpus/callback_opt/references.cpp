using U = unsigned long long;
struct Unit {
    U hp, armor, delay;
};
using Rate = U (*)(const Unit&, U);
U score(const Unit& u, U x) {
    return u.hp * (u.armor + 1) + (u.delay ^ x);
}
U pick(Rate rate, U x, U y) {
    Unit units[5]{};
    for (U i = 0; i < 5; ++i) {
        units[i].hp = x >> (i * 8) & 255;
        units[i].armor = y >> (i * 8) & 127;
        units[i].delay = (x ^ y) >> (i * 4) & 15;
    }
    U best = 0;
    for (U i = 0; i < 5; ++i) {
        Unit& u = units[i];
        u.hp += i + 3;
        U cost = rate(u, i + y);
        u.hp ^= cost;
        if (cost > best) best = cost + u.hp;
    }
    return best;
}
U strategy(U x, U y) {
    return pick(score, x, y) + pick(score, y, x);
}

int main() {
    U h = 3;
    for (U i = 0; i < 24; ++i)
        h = h * 13 + strategy(i * 37 + 1, h ^ (i + 123));
    return int(h & 65535);
}
