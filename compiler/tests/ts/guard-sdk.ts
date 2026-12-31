// The SDK's u64 type is VM-specific. Exercise the policy data path in
// advtsc without requiring a battle host or making any system calls.
import { Hero } from "../../../sdk/ts/hero";
import { Policy, ProposalRank, Team } from "../../../sdk/ts/team";

function choose(hero: Hero): ProposalRank | undefined {
    if (hero.id === 0) return undefined;
    return new ProposalRank(3, number(hero.id) * 21);
}
const team = new Team([new Policy(choose, 1), undefined, new Policy(choose, 2), undefined, undefined]);

export function decide() {
    const active = team.slots.filter<Policy>((p, i, array): p is Policy => p !== undefined);
    if (active.length !== 2) return -1;
    // Keep the original positions when constructing Hero handles.
    const scores = team.slots.map((p, i) => p === undefined ? undefined : p.choose(new Hero(u64(i))));
    const latest = scores.findLast<ProposalRank>((rank, i): rank is ProposalRank => rank !== undefined);
    return latest?.score ?? -2;
}
