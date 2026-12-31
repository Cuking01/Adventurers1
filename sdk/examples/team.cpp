#include <adv/team.hpp>

// Five interchangeable entry points. They can also live in separate object files.
game::ProposalRank attack(game::Hero me) {
    auto basic = me.skill((me.type().value() << 3) | 1);
    auto n = game::count(1).value();
    for (unsigned i = 0; i < n; ++i) {
        auto action = basic.action(game::enemy + i);
        if (action.propose() == game::SysStatus::Success) return game::ProposalRank{1};
    }
    return {};
}
game::ProposalRank wait(game::Hero) { return {}; }
game::ProposalRank urgent(game::Hero me) {
    auto choice = attack(me);
    choice.priority = 2;
    return choice;
}

void decide() {
    game::Team team{{{attack, 1}, {wait, 0}, {urgent, 4}, {attack, 2}, {attack, 3}}};
    auto winner = team.select();
    if (winner != game::none) game::Hero(winner).commit();
}
