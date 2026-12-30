import { Skill } from "../sdk/ts/skill";
import { enemy } from "../sdk/ts/query";
import { Hero } from "../sdk/ts/hero";
import { Policy, Proposal, Team } from "../sdk/ts/team";

function choose(me: Hero): Proposal | undefined {
    const params: u64[] = [4, 8, 15, 16, 23];
    const skill = new Skill(me.id, 0x89);
    const action = skill.action(enemy, params);
    params[0] = 0;
    if (!action.canTarget() || action.cost()!.ap !== 29) return undefined;
    return new Proposal(action, 2);
}

export function decide(): void {
    const team = new Team([new Policy(choose, 0)]);
    const proposal = team.select();
    if (proposal !== undefined) proposal.action.cast();
}
