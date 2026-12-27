using U = unsigned long long;
struct Unit {
    U hp, armor, haste;
};

U buffs(U n) {
    if (n == 0) return 0;
    U prior = buffs(n - 1);
    return prior * 17 + n;
}

U score(U x, U y) {
    Unit choices[2] = {{x & 255ULL, (x >> 8) & 255ULL, x >> 16}, {y & 255ULL, (y >> 8) & 255ULL, y >> 16}};
    U result = 0;
    for (U i = 0; i < 12; ++i) {
        const Unit& target = choices[(x >> i) & 1];
        result += target.hp * target.armor + (target.haste ^ buffs(i & 1));
    }
    return result;
}

int main() {
    return int(score(123456, 1234));
}
