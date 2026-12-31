#include "policies.hpp"

void decide() {
    tactics::scout();
    game::Team team{{{tactics::guard, 1}, {tactics::mage, 0}, {tactics::hunter, 1}}};
    auto slot = team.select();
    if (slot != game::none) game::Hero(slot).commit();
}
