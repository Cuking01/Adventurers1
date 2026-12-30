#include <adv/team.hpp>

game::Proposal proposeStrike(game::Hero me) {
    unsigned params[5] = {4, 8, 15, 16, 23};
    auto skill = me.skill(0x89);
    auto action = skill.action(game::enemy, params, 5);
    params[0] = 0;
    if (!action.canTarget().value() || action.cost().value().ap != 29) __adv_trap(41);
    return game::propose(action, 2);
}

void decide() {
    game::Team team{{{proposeStrike, 0}}};
    auto winner = team.select();
    if (!winner.present) __adv_trap(42);
    auto copy = winner.action;
    copy.extra[0] = 99;
    if (copy.cast() != game::SysStatus::InvalidArgument) __adv_trap(43);
    if (winner.action.cast() != game::SysStatus::Success) __adv_trap(44);
    winner.action.extra[0] = 0;
}
