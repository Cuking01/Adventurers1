import { count } from "../../sdk/ts/battle";
import { Hero } from "../../sdk/ts/hero";
import { ProposalRank, Strategy } from "../../sdk/ts/team";
import { Success } from "../../sdk/ts/query";
import { scout } from "./targets";
import { guard } from "./copper";
import { mage } from "./ice";
import { hunter } from "./sunshine";

let cursor: u64 = 0;
const policies: Strategy[] = [guard, mage, hunter, guard, mage];

export function decide(): void {
    scout();
    const n = count(0)!;
    let winner: Hero | undefined = undefined;
    let best: ProposalRank | undefined = undefined;
    for (let i: u64 = 0; i < n; ++i) {
        const slot = (cursor + i) % n;
        const me = new Hero(slot);
        if (!me.alive()) continue;
        const rank = policies[number(slot)](me);
        if (rank === undefined || !me.hasProposal()) continue;
        if (best === undefined || rank.priority > best.priority ||
            (rank.priority === best.priority && rank.score > best.score)) {
            winner = me;
            best = rank;
        }
    }
    if (winner !== undefined && winner.commit() === Success) cursor = winner.id + 1;
}
