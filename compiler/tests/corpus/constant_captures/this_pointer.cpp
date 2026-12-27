struct Gauge {
    int n;
    constexpr auto update() {
        return [owner = this](int step) {
            owner->n += step;
            return owner;
        };
    }
};
constexpr int run() {
    Gauge gauge{10};
    auto step = gauge.update();
    return step(8) == &gauge ? gauge.n : 0;
}
static_assert(run() == 18);
int main() {
    return run();
}
