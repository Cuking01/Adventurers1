#include <utility>
struct Checkpoint {
    int n;
    constexpr Checkpoint(int v) : n(v) {}
    explicit constexpr Checkpoint(const Checkpoint& x) : n(x.n + 3) {}
    explicit constexpr Checkpoint(Checkpoint&& x) : n(x.n + 8) { x.n = 0; }
};
constexpr Checkpoint base(6);
constexpr auto saved{base};
static_assert(saved.n == 9);
constexpr int score() {
    Checkpoint a(1);
    auto b(a);
    auto c{std::move(a)};
    return b.n * 100 + c.n * 10 + a.n;
}
static_assert(score() == 490);
int main() {
    return score() + saved.n;
}
