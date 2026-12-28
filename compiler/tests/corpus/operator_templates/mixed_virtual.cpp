struct Offset {
    int adjust;
};
struct Rule {
    virtual int operator+(int n) const { return n; }
};
struct Double : Offset, Rule {
    int operator+(int n) const override { return 2 * n + adjust; }
};
int operator+(const Rule&, double n) {
    return int(n) + 1;
}
int apply(const Rule& rule) {
    return (rule + 5) * 10 + (rule + 3.0);
}
int main() {
    Double d;
    d.adjust = 2;
    return apply(d);
}
