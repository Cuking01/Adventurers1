#include <utility>
struct Charge {
    int n;
    constexpr Charge(int n) : n(n) {}
    Charge(const Charge&) = delete;
    constexpr Charge(Charge&&) = default;
    Charge& operator=(const Charge&) = delete;
    constexpr Charge& operator=(Charge&&) = default;
};
struct Pack {
    Charge items[2];
};
constexpr Pack generate(int n) {
    Pack pack{{Charge{n}, Charge{n + 1}}};
    return pack;
}
constexpr int run() {
    Pack input = generate(4);
    Pack output = generate(1);
    output = std::move(input);
    return 10 * output.items[0].n + output.items[1].n;
}
static_assert(run() == 45);
int main() {
    return run();
}
