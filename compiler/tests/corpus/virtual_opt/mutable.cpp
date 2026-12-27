using U = unsigned long long;
struct Base {
    U bias = 3;
    virtual U score(U v) const = 0;
    virtual U other(U v) const = 0;
};
struct Derived : Base {
    U score(U v) const override { return bias + v; }
    U other(U v) const override { return (bias ^ v) * 7; }
};
using Slot = U (Base::*)(U) const;
Slot table[2]{&Base::score, &Base::other};
U state = 7;
U strategy(U x, U y) {
    Derived d;
    d.bias = x;
    U value = (d.*table[0])(y);
    Slot* write = table + (state & 1);
    *write = (state & 2) ? &Base::other : &Base::score;
    ++state;
    return value + (d.*table[0])(y);
}

int main() {
    U hash = ~0ULL;
    for (U i = 0; i < 32; ++i)
        hash = hash * 13 + strategy(hash, i * (i + 7));
    return int(hash & 65535ULL);
}
