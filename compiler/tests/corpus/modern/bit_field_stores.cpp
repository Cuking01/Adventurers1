// Only use field values for the native oracle. Host layout and padding vary.
using Word = unsigned long long;
struct Packet {
    Word slot : 4 = 0;
    Word spare : 28 = 0;
    Word team : 1 = 0;
    Word tag : 31 = 0;
};
struct Wrapped {
    Word prefix;
    Packet data;
};
struct Dependent {
    Word key : 4 = 9;
    Word next : 60 = key + 2;
};
struct Mixed {
    long long delta : 6;
    Word count : 57;
    bool done : 1;
};

Word observe(Packet& value) {
    Word old = value.slot;
    value.tag = value.spare + 10;
    value.slot = 8;
    return old;
}

int check(Word slot, Word team, bool alias) {
    Packet p{slot, 7, team, 3};
    if (p.slot != (slot & 15) || p.team != (team & 1) || p.spare != 7 || p.tag != 3) return 1;
    p.slot = team;
    p.slot = 5;
    p.spare = 4;
    p.team = observe(p);
    if (p.team != 1 || p.slot != 8 || p.tag != 14) return 2;

    Packet other{2, 0, 0, 0};
    Packet* chosen = alias ? &p : &other;
    p.slot = 7;
    p.spare = chosen->slot + 10;
    p.slot = 3;
    if (p.spare != (alias ? 17 : 12)) return 3;
    chosen->slot = 6;
    p.team = 0;
    p.spare = p.slot++;
    if (p.slot != (alias ? 7 : 4) || p.spare != (alias ? 6 : 3) || p.tag != 14) return 4;

    Wrapped w{99, {3, 4, 1, 9}};
    w.data.slot = slot;
    w.data.team = team;
    if (w.prefix != 99 || w.data.slot != (slot & 15) || w.data.team != (team & 1) || w.data.spare != 4 ||
        w.data.tag != 9)
        return 5;
    Mixed m{-4, slot, team != 0};
    if (m.delta != -4 || m.count != (slot & ((1ULL << 57) - 1)) || m.done != (team != 0)) return 6;
    return 0;
}

int main() {
    Dependent d{};
    if (d.next != 11) return 7;
    int first = check(~0ULL, 2, true);
    if (first) return first;
    return check(33, 0, false);
}
