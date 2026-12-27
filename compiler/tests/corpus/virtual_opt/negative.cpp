using U = unsigned long long;
struct Pad {
    U seed = 2;
};
struct Stats {
    U hp = 5;
};
struct Hero : Pad, Stats {
    U adjust(U v) const { return seed * hp + v; }
};
using Action = U (Stats::*)(U) const;
Action action = static_cast<Action>(&Hero::adjust);
U strategy(U x, U y) {
    Hero h;
    h.hp = x;
    h.seed = x ^ y;
    return (h.*action)(y);
}

int main() {
    U hash = ~0ULL;
    for (U i = 0; i < 32; ++i)
        hash = hash * 13 + strategy(hash, i * (i + 7));
    return int(hash & 65535ULL);
}
