struct Bonus {
    int points;
};
struct Setting {
    int id;
};
struct Both : Setting, Bonus {};
struct Rule {
    virtual operator Bonus() const = 0;
};
struct Fixed : Setting, Rule {
    Fixed(int n) { id = n; }
    operator Bonus() const override { return {id + 2}; }
};
struct Mixed {
    int n;
    operator Both() const { return {{1}, {n + 3}}; }
};
struct BonusRule {
    int n;
    operator Bonus() const { return {n}; }
};
struct Extra : Setting, BonusRule {};
int pick(Bonus b) {
    return b.points;
}
int pick(int) {
    return -1;
}
int main() {
    Fixed fixed(4);
    const Rule& rule = fixed;
    Extra extra{{2}, {8}};
    Bonus b = Mixed{7};
    return pick(rule) * 1000 + pick(extra) * 100 + b.points;
}
