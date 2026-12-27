using U = unsigned long long;

U mix(U x, U y) {
    for (U i = 0; i < 16; ++i)
        x = x * 33 ^ y;
    return x;
}

U packed(U x, U y) {
    for (U i = 0; i < 16; ++i)
        x += (y >> (i * 3)) & 7;
    return x;
}

struct Item {
    U health, defense, charge;
};

U walk(U x, U y) {
    Item values[5] = {{x, 41, 3}, {y, 23, 9}, {x + y, 5, 1}, {x ^ y, 13, 12}, {y * 7, 6, 0}};
    U total = 0;
    for (int i = 0; i < 5; ++i) {
        const Item& unit = values[i];
        total += unit.health * (100 + unit.defense) + unit.charge;
    }
    return total;
}

int main() {
    U state = ~0ULL;
    for (U round = 1; round <= 9; ++round) {
        U flags = mix(round, state);
        U available = packed(flags, state);
        state ^= walk(available, flags);
    }
    return int(state & 65535ULL);
}
