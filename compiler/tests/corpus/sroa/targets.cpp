using U = unsigned long long;
struct Unit {
    U hp, armor, charge;
};

U rank(U x, U y) {
    Unit team[2] = {{x & 1023ULL, x >> 20 & 255ULL, x & 3ULL}, {y & 1023ULL, y >> 20 & 255ULL, y & 3ULL}};
    U cost = 0, eligible = 0;
    for (U i = 0; i < 10; ++i) {
        const Unit& target = team[(x >> i) & 1];
        if (!target.hp || target.charge < (i & 3ULL)) continue;
        U score = (target.hp + i) * (target.armor + 128ULL);
        if (!eligible || cost > score) cost = score;
        ++eligible;
    }
    return eligible * 0x1000000ULL + cost;
}

int main() {
    U hash = 0;
    for (U i = 0; i < 16; ++i)
        hash = hash * 17 + rank(i * 1234567, (i + 1) * 9876543);
    return int(hash & 65535ULL);
}
