struct Skill {
    int bonus;
    constexpr int add(int n) const { return n; }
    template <class T = int> constexpr int add(T n) const { return n + bonus; }
};
constexpr auto gain = &Skill::add<>;
constexpr int test() {
    Skill s{3};
    int (Skill::*other)(int) const = &Skill::add<>;
    return (s.*gain)(4) + (s.*other)(5);
}
static_assert(test() == 15);
int main() {
    return test();
}
