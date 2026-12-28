#include <utility>
#include <concepts>

namespace game {
struct Locked {
    int score;
    constexpr Locked(int value) : score(value) {}
    Locked(const Locked&) = delete;
    Locked& operator=(const Locked&) = delete;
};
constexpr void swap(Locked& a, Locked& b) {
    int saved = a.score;
    a.score = b.score;
    b.score = saved;
}
struct Fixed { const int id; };
}

struct Plan {
    int weight;
    constexpr Plan(int n) : weight(n) {}
    constexpr Plan(Plan&& from) : weight(from.weight) { from.weight = 0; }
    constexpr Plan& operator=(Plan&& from) {
        weight = from.weight;
        from.weight = 0;
        return *this;
    }
};

using Row = int[2];
static_assert(std::swappable<int> && std::swappable<int&&> && !std::swappable<const int>);
static_assert(!std::swappable<void> && !std::swappable<game::Fixed>);
static_assert(std::swappable<Row> && !std::swappable<const Row>);
static_assert(std::swappable_with<int&, int&> && !std::swappable_with<int, int>);
static_assert(std::swappable_with<Row&, Row&> && !std::swappable_with<Row&, int(&)[3]>);
static_assert(!std::swappable_with<int&, const int&>);
static_assert(std::swappable<game::Locked[2]> && !std::movable<game::Locked>);
static_assert(std::swappable<Plan> && std::movable<Plan> && !std::copyable<Plan>);

constexpr int exchange() {
    int a[2][2]{{1, 2}, {3, 4}}, b[2][2]{{5, 6}, {7, 8}};
    std::ranges::swap(a, b);
    game::Locked left[]{2, 7}, right[]{9, 1};
    std::ranges::swap(left, right);
    Plan x(12), y(18);
    std::ranges::swap(x, y);
    return a[1][0] + b[0][1] + left[0].score + right[1].score + x.weight + y.weight;
}
static_assert(exchange() == 55);
int main() { return exchange(); }
