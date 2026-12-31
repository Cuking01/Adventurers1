#include <adv/team.hpp>

game::ProposalRank proposeStrike(game::Hero me) {
    unsigned wire[8] = {0, 0, 0, 4, 8, 15, 16, 23};
    auto action = me.skill(0x89).withParams(game::enemy, wire, 8);
    if (!action.canTarget().value() || action.cost().value().ap != 29) __adv_trap(41);
    if (action.propose() != game::SysStatus::Success) __adv_trap(42);
    wire[3] = 99;
    if (action.propose() != game::SysStatus::InvalidArgument) __adv_trap(43);
    return game::ProposalRank{2};
}

void decide() {
    game::Team team{{{proposeStrike, 0}}};
    auto winner = team.select();
    if (winner != 0 || game::Hero(winner).commit() != game::SysStatus::Success) __adv_trap(44);
}
