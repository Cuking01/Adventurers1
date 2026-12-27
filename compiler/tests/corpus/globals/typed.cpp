int seed = 3;
auto bump() -> decltype(seed) { return ++seed; }
auto ticks = bump();
decltype(ticks) period = 10;
decltype((period)) delay = period;
auto update() -> decltype((ticks)) { return ticks; }

int main() {
    delay -= 2;
    update() += 3;
    return seed * 100 + ticks * 10 + period;
}
