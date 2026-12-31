import { enemy } from "../sdk/ts/query";
import { Hero } from "../sdk/ts/hero";
import { Policy, ProposalRank, Team } from "../sdk/ts/team";

let trace: u64 = 0;

function choose(me: Hero): ProposalRank | undefined {
    trace = trace * 10 + me.id + 1;
    if (me.skill(0x89).propose(enemy) !== 0) return undefined;
    return new ProposalRank(me.id === 0 ? u64(0) : u64(2), me.id < 2 ? 99 : me.id === 2 ? -1 : 2);
}

export function decide(): void {
    const team = new Team([new Policy(choose, 0), new Policy(choose, 3), new Policy(choose, 2),
                           new Policy(choose, 2), new Policy(choose, 2)]);
    const winner = team.select();
    if (trace === 12345 && winner !== undefined) winner.commit();
}
