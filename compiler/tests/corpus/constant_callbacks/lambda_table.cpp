using Rule = int (*)(int);
struct Strategy {
    int cost;
    Rule evaluate;
};
constexpr Strategy rules[] = {{2, [](int n) { return n * 3; }}, {4, [](auto n) { return 11 - n; }}};
constexpr int pick(int mp) {
    int best = 0;
    for (auto& rule : rules)
        if (mp >= rule.cost) {
            int value = rule.evaluate(mp - rule.cost);
            if (value > best) best = value;
        }
    return best;
}
static_assert(pick(2) == 0 && pick(4) == 11 && pick(7) == 15);
int main() {
    return pick(3) + pick(6);
}
