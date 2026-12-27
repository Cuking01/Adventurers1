struct Actor {
    int base = 10;
    int up(int n) const { return base + n; }
    int down(int n) const { return base - n; }
};
using F = int (Actor::*)(int) const;
F choose(bool positive) {
    return positive ? &Actor::up : &Actor::down;
}
struct Selection {
    F field;
};
int main() {
    Selection pick{choose(true)};
    const F& other = pick.field;
    Actor a;
    auto run = [&a](F op, int n) { return (a.*op)(n); };
    int sum = run(other, 7);
    pick.field = choose(false);
    return 10 * sum + run(other, 4);
}
