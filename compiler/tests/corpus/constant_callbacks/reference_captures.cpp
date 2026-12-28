#include <utility>
using Action = int(int);

constexpr int gain(int x) {
    return x + 3;
}
constexpr int consume(int x) {
    return x - 1;
}
constexpr auto make(Action& f, Action& g) {
    return [f, &g, bonus = f](int x) { return f(g(bonus(x))); };
}
constexpr auto saved = make(gain, consume);
static_assert(saved(2) == 7);

constexpr int run(int x) {
    auto& ref = consume;
    auto a = [&ref](int n) { return ref(n); };
    auto b = [ref](int n) { return ref(n); };
    return a(b(std::move(ref)(x)));
}
static_assert(run(8) == 5);
int main() {
    auto live = make(consume, gain);
    return live(6) + saved(6) + run(10);
}
