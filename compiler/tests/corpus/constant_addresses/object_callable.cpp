struct Scale {
    int factor;
    constexpr int operator()(int n) const { return n * factor; }
};
struct Skill {
    static constexpr Scale scale{3};
    static const int cost = 4;
    constexpr int price(int n) const { return scale(n) + this->cost; }
};
constexpr int total() {
    Skill skill{};
    auto p = &skill;
    return p->scale(skill.cost) + Skill{}.price(2) + p->scale.factor;
}
static_assert(total() == 25);
int main() {
    return total();
}
