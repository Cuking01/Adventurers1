struct Skill {
    int cooldown;
    constexpr int delay(int n) const { return cooldown + n; }
    constexpr int evaluate(int n) {
        auto cost = [=, this](int x) { return delay(x) + n; };
        auto wait = [&] {
            --cooldown;
            return cost(n);
        };
        int a = wait();
        n = 4;
        return a * 10 + wait();
    }
};
constexpr int run() {
    Skill s{8};
    return s.evaluate(2);
}
static_assert(run() == 122);
int main() {
    return run();
}
