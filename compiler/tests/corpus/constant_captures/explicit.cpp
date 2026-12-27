class Counter {
    int count;

  public:
    constexpr explicit Counter(int n) : count(n) {}
    constexpr void add(int amount) { count += amount; }
    constexpr auto stepper() {
        return [this](int amount) {
            add(amount);
            return this->count + (*this).count;
        };
    }
    constexpr int current() const { return count; }
};
constexpr int run() {
    Counter steps(5);
    auto step = steps.stepper();
    int part = step(4);
    auto more = step;
    int total = more(3);
    return part + total + steps.current();
}
static_assert(run() == 54);
int main() {
    return run();
}
