struct Gauge {
    int amount;
    constexpr Gauge(int n) : Gauge(n, n + 1) { ++amount; }
    constexpr Gauge(int a, int b) : amount(a + b) {}
};
struct Actor {
    Gauge health;
    Gauge mana = 3;
};
constexpr Actor actor{5};
constexpr Gauge slots[] = {1, 2, 4};
constexpr int sum() {
    Actor copy{7};
    return actor.health.amount + copy.mana.amount + copy.health.amount + slots[2].amount;
}
static_assert(sum() == 46);
int main() {
    return sum();
}
