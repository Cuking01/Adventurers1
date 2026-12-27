struct Damage {
    int value;
    constexpr auto adjust() {
        return [*this](int n) mutable {
            value += n;
            return [this](int x) { return value + x; };
        };
    }
};
constexpr int run() {
    auto copy = Damage{4}.adjust();
    auto first = copy(3);
    int a = first(2);
    auto second = copy(7);
    return a + first(1) + second(3);
}
static_assert(run() == 41);
int main() {
    return run();
}
