using U = unsigned long long;
U unused(U x) {
    return x + 17;
}
struct Pad {
    U v = 2;
    U w = 3;
};
struct Stats {
    U hp = 3;
    U read(U x) const { return x + hp; }
};
struct Unit : Pad, Stats {
    U mix(U x) const { return v * x + hp * w; }
};
using F = U (Unit::*)(U) const;
using R = U (Stats::*)(U) const;
U strategy(U x, U y) {
    Unit u;
    u.hp = x;
    F f = &Stats::read;
    R g = static_cast<R>(&Unit::mix);
    return (u.*f)(y) + (u.*g)(y);
}

int main() {
    U hash = ~0ULL;
    for (U i = 0; i < 32; ++i)
        hash = hash * 17 + strategy(hash, i * 37);
    return int(hash & 65535ULL);
}
