import { Hero } from "../../sdk/ts/hero";
import { Sunshine } from "../../sdk/ts/heroes/sunshine";
import { count } from "../../sdk/ts/battle";
import { enemy, Success } from "../../sdk/ts/query";
import { ProposalRank } from "../../sdk/ts/team";

export function choose(hero: Hero): ProposalRank | undefined {
    const me = new Sunshine(hero.id);
    const n = count(1)!;
    for (let i: u64 = 0; i < n; ++i) {
        const target = enemy + i;
        if (me.assassinate().propose(target) === Success)
            return new ProposalRank(2);
        if (me.dagger().propose(target) === Success)
            return new ProposalRank(1);
    }
    return undefined;
}
