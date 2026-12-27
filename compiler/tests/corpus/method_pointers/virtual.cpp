struct First {
    int state = 3;
};
struct Target {
    int base = 5;
    virtual int score(int x) const = 0;
    int simple(int n) const { return base + n; }
};
struct Hero : First, Target {
    int score(int n) const override { return state * base + n; }
};
using Rule = int (Target::*)(int) const;
int apply(const Target* t, Rule r, int n) {
    return (t->*r)(n);
}
int main() {
    Hero hero;
    int (Hero::*virtualRule)(int) const = &Target::score;
    Rule a = &Target::score, b = &Target::simple;
    return apply(&hero, a, 4) + apply(&hero, b, 6) + (hero.*virtualRule)(7);
}
