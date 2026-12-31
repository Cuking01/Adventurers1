import { Hero } from "../../sdk/ts/hero";
import { Copper } from "../../sdk/ts/heroes/copper";
import { ProposalRank } from "../../sdk/ts/team";
import { Success } from "../../sdk/ts/query";
import { areaHits, areaStart, strike, wait } from "./targets";

export function guard(hero: Hero): ProposalRank {
    const me = new Copper(hero.id);
    const r = me.resources()!;
    if (r.hp > r.maxHp * 0.3 && me.taunt().remaining() === 0 &&
        me.taunt().propose() === Success)
        return new ProposalRank(4, r.hp / r.maxHp);

    const slash = me.charge();
    const ready = slash.remaining() === 0;
    if (ready && r.ap < slash.baseCost()!.ap) return wait;
    if (!ready && r.ap < me.sword().baseCost()!.ap) return wait;

    let rank: u64 = strike(me.sword()) ? u64(1) : u64(0);
    if (ready && strike(slash)) rank = 2;
    if (areaHits() >= 2 && me.gale().remaining() === 0 && me.fortitude()!.valid() &&
        me.gale().propose(areaStart()) === Success)
        rank = 3;
    return new ProposalRank(rank, r.ap / r.maxAp);
}
