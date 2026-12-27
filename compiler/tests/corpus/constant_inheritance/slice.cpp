struct Marker {
    int n;
};
struct Energy {
    int value;
};
struct Hero : Marker, Energy {
    int hp;
};
constexpr Energy saved(Hero x) {
    return x;
}
constexpr int combine(Energy previous, int current) {
    return previous.value * 100 + current;
}
constexpr int run() {
    Hero hero{{5}, {11}, 80};
    Energy start = hero;
    hero.value = 6;
    auto before = saved(hero);
    Energy& stock = hero;
    stock = start;
    return combine(hero, before.value);
}
static_assert(run() == 1106);
int main() {
    return run();
}
