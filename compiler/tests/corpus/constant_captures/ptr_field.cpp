struct Key {
    int amount;
};
class Plan {
    Key* selected;

  public:
    constexpr explicit Plan(Key& slot) : selected(&slot) {}
    constexpr void reset(Key& slot) { selected = &slot; }
    constexpr auto bind() const {
        return [*this](int n) {
            selected->amount += n;
            return selected->amount;
        };
    }
};
constexpr int run() {
    Key a{3}, b{6};
    Plan plan(a);
    auto update = plan.bind();
    plan.reset(b);
    int x = update(5);
    int y = plan.bind()(7);
    return x * 10 + y;
}
static_assert(run() == 93);
int main() {
    return run();
}
