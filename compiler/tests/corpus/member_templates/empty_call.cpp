struct Damage {
    int base;
    constexpr int scale(int points) const { return base + points; }
    template <class T> constexpr int scale(T points) const { return base * points; }
    constexpr int cast() const { return scale<>(2); }
};
template <class Rule> constexpr int repeat(const Rule& rule) {
    return rule.template scale<>(3);
}
constexpr int test() {
    Damage rule{7};
    const auto* p = &rule;
    return rule.scale(3) + p->scale<>(4) + rule.cast() + repeat(rule);
}
static_assert(test() == 73);
int main() {
    return test();
}
