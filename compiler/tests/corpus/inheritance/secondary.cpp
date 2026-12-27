struct Position {
    int x = 2;
    int y = 4;
};
struct Cooldown {
    int ticks = 8;
    void advance(int n) { ticks -= n; }
};
struct Hero : Position, Cooldown {
    int energy = 7;
};

Cooldown* delayed(Hero* hero) { return hero; }

int main() {
    if (delayed(nullptr) != nullptr) return -1;
    Hero hero;
    Cooldown* p = delayed(&hero);
    p->advance(3);
    return hero.x * 1000 + hero.y * 100 + hero.ticks * 10 + hero.energy;
}
