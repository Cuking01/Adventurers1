import { Hero } from "../../sdk/ts/hero";
import { Ice } from "../../sdk/ts/heroes/ice";
import { count } from "../../sdk/ts/battle";
import { enemy, Success } from "../../sdk/ts/query";
import { ProposalRank } from "../../sdk/ts/team";

export function choose(hero: Hero): ProposalRank | undefined {
    const me = new Ice(hero.id);
    const n = count(1)!;
    for (let i: u64 = 0; i < n; ++i) {
        const target = enemy + i;
        if (me.frostBolt().propose(target) === Success)
            return new ProposalRank(2);
        if (me.staff().propose(target) === Success)
            return new ProposalRank(1);
    }
    return undefined;
}
