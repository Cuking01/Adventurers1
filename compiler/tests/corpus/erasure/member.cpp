#include <functional>
struct Actor {
    int hp;
    int gain(int n) { return hp += n; }
};
int main() {
    std::function<int&(Actor&)> life(&Actor::hp);
    std::function<int(Actor&, int)> heal(&Actor::gain);
    Actor a{9};
    life(a) = 4;
    if (heal(a, 7) != 11) return -1;
    std::function<void(Actor&, int)> step(&Actor::gain);
    step(a, 12);
    return a.hp;
}
