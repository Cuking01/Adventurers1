import { Hero } from "../../sdk/ts/hero";
import { Ice } from "../../sdk/ts/heroes/ice";
import { ProposalRank } from "../../sdk/ts/team";
import { Success } from "../../sdk/ts/query";
import { areaHits, areaStart, strike, wait } from "./targets";

export function mage(hero: Hero): ProposalRank {
    const me = new Ice(hero.id);
    const r = me.resources()!;
    const club = me.ultimate();
    if (club.remaining() === 0 && r.mp >= club.cost()!.mp) {
        if (club.propose() !== Success) return wait;
        return new ProposalRank(5, r.mp / r.maxMp);
    }

    const rain = me.iceRain();
    let spread = false;
    if (areaHits() >= 2 && rain.remaining() === 0) {
        const cost = rain.cost(areaStart())!;
        spread = r.mp >= cost.mp;
        if (spread && r.ap < cost.ap) return wait;
    }
    let rank: u64 = 0;
    if (me.frostBolt().remaining() === 0 && strike(me.frostBolt()))
        rank = 2;
    else if (r.ap >= me.staff().baseCost()!.ap && strike(me.staff()))
        rank = 1;
    if (spread && rain.propose(areaStart()) === Success) rank = 3;
    return new ProposalRank(rank, r.ap / r.maxAp);
}
