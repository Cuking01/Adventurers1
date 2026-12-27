struct Tag {};
struct Stats {
    int hp;
    int mp;
};
struct Marker {};
struct Actor : Tag, Stats, Marker {};
struct Hero : Actor {};
constexpr int play(int n) {
    Hero hero{};
    hero.hp = n;
    hero.mp = 3;
    auto [oldHp, oldMp] = hero;
    auto& [hp, mp] = hero;
    hp -= 2;
    mp += 1;
    return 100 * hero.hp + 10 * hero.mp + oldHp + oldMp;
}
static_assert(play(8) == 651);
int main() {
    return play(9);
}
