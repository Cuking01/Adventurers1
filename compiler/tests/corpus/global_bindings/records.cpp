#include <type_traits>

struct Values {
    int hp;
    int& mana;
    unsigned mode : 3;
    unsigned level : 5;
};
int mp = 6;
Values actor{19, mp, 2, 27};
auto [hp, mana, mode, level] = actor;
auto& [health, energy, stance, rank] = actor;
int start = hp + health + energy;
static_assert(std::is_same_v<decltype(hp), int>);
static_assert(std::is_same_v<decltype((health)), int&>);
static_assert(std::is_same_v<decltype(mana), int&>);

int read() {
    return hp * 2 + health + mana + mp + mode + stance;
}
int main() {
    health -= 5;
    hp += 1;
    energy += 3;
    mode = 4;
    stance = 7;
    if (&hp == &actor.hp || &health != &actor.hp || &mana != &energy) return -1;
    if (level != 27 || rank != 27 || actor.mode != 7) return -2;
    return read() + start;
}
