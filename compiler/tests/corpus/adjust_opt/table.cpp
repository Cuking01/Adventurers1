using U = unsigned long long;
U unused(U x) {
    return x - 17;
}
U bump(U x) {
    return x + 3;
}
U skip(U x) {
    return x ^ 7;
}
struct Pad {
    U a = 3, b = 5;
};
struct Stats {
    U hp = 0;
    U read(U x) const { return hp + x; }
};
struct Unit : Pad, Stats {
    U mix(U x) const { return x * b + (hp ^ a); }
};
using F = U (Unit::*)(U) const;
using G = U (*)(U);
struct Entry {
    U marker;
    F action;
    G policy;
    const U* factor;
};
constexpr U table[]{1, 2, 3, 4, 5};
constexpr Entry entries[]{{0x200000001ULL, &Stats::read, bump, &table[3]},
                          {0xffffffff00000002ULL, &Unit::mix, skip, &table[1]}};
U strategy(U x, U y) {
    auto& entry = entries[x & 1];
    Unit u;
    u.hp = x;
    return entry.marker + entry.policy((u.*entry.action)(y)) * *entry.factor;
}
int main() {
    U hash = 0;
    for (U i = 0; i < 32; ++i)
        hash = hash * 13 + strategy(i, hash);
    return int(hash & 65535ULL);
}
