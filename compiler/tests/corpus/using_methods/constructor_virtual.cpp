struct Cost {
    int value = 2;
};
struct Rule {
    int bias;
    explicit Rule(int n) : bias(n) {}
    virtual int score(int n) const = 0;
};
struct Pick final : Cost, Rule {
    using Rule::Rule;
    int total = value + bias;
    int score(int n) const override { return total * n; }
};
int run(const Rule& r) {
    return r.score(3);
}
int main() {
    Pick p{4};
    Pick q = p;
    return run(q) + run(p);
}
