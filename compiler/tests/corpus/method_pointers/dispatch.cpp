struct Packet {
    int a, b;
};
struct Sink {
    int base = 7;
    virtual Packet convert(Packet p) const {
        p.a += base;
        return p;
    }
    virtual void store(int& target) { target += base; }
};
struct Scale {
    int factor = 3;
    virtual int scale(int x) const { return factor * x; }
};
struct Combo : Scale, Sink {
    Packet convert(Packet p) const override { return {scale(p.b), p.a + base}; }
    void store(int& target) override { target += base * factor; }
};
using Transform = Packet (Sink::*)(Packet) const;
using Action = void (Sink::*)(int&);
Transform selected = &Sink::convert;
Action act = &Sink::store;
Packet run(Sink& receiver, Transform f, Packet p) {
    (receiver.*act)(p.a);
    return (receiver.*f)(p);
}
int main() {
    Combo combo;
    Sink sink;
    auto a = run(combo, selected, Packet{4, 2});
    auto b = run(sink, selected, a);
    return b.a * 10 + b.b;
}
