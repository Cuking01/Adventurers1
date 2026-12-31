#include <adv/team.hpp>

unsigned arbitrate(const game::Team& team) {
    return team.select();
}
