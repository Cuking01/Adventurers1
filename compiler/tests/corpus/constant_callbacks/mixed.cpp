constexpr int next(int n) {
    return n + 4;
}
struct Buffer {
    int n;
};
struct Effect {
    int cost;
    constexpr int pay(int n) const { return n - cost; }
    static constexpr int refund(int n) { return 2 * n; }
};
struct Unit : Buffer, Effect {};
struct Rule {
    int (*scale)(int);
    int (Unit::*adjust)(int) const;
    int n;
};
constexpr Rule rules[] = {{&Effect::refund, &Effect::pay, 1}, {next, &Effect::pay, 2}};
constexpr int total(Unit unit) {
    int value = 0;
    for (int i = 0; i < 2; ++i) {
        auto rule = rules[i];
        value += (unit.*rule.adjust)(rule.scale(rule.n));
    }
    return value;
}
static_assert(total(Unit{{6}, {1}}) == 6);
int main() {
    return total(Unit{{19}, {3}}) + 100;
}
