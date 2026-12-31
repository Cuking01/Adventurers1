import { Hero } from "../../sdk/ts/hero";
import { Sunshine } from "../../sdk/ts/heroes/sunshine";
import { ProposalRank } from "../../sdk/ts/team";
import { Stealth } from "../../sdk/ts/buff";
import { none, Success } from "../../sdk/ts/query";
import { strike, wait } from "./targets";

export function hunter(hero: Hero): ProposalRank {
    const me = new Sunshine(hero.id);
    const hidden = me.has(Stealth);
    if (!hidden && me.conceal().remaining() === 0 && me.conceal().propose() === Success)
        return new ProposalRank(4);

    const prey = me.prey()!;
    if (prey === none && me.hunt().remaining() === 0 && strike(me.hunt()))
        return new ProposalRank(4);
    if (hidden && me.potential()! < 12) return wait;
    const ap = me.ap()!;
    if (me.assassinate().remaining() === 0 && strike(me.assassinate(), prey))
        return new ProposalRank(hidden ? u64(5) : u64(3), ap / me.maxAp()!);
    if (strike(me.dagger(), prey))
        return new ProposalRank(hidden ? u64(4) : u64(1), ap / me.maxAp()!);
    return wait;
}
