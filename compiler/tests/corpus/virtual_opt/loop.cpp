using U = unsigned long long;
struct Pad {
    U p = 42;
};
struct Base {
    U bias = 3;
    virtual U score(U v) const = 0;
    virtual U other(U v) const = 0;
};
struct Derived : Pad, Base {
    U score(U v) const override { return bias + v; }
    U other(U v) const override { return (bias ^ v) * 7; }
};

U strategy(U x, U y) {
    Derived d;
    d.bias = x;
    Base& r = d;
    for (U i = 0; i < 5; ++i)
        y = r.score(y);
    return y;
}

int main() {
    U hash = ~0ULL;
    for (U i = 0; i < 32; ++i)
        hash = hash * 13 + strategy(hash, i * (i + 7));
    return int(hash & 65535ULL);
}
