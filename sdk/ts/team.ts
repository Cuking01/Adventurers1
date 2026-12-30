import { Hero } from "./hero";
import { Action } from "./skill";
import { count } from "./battle";

export class Proposal {
    constructor(public readonly action: Action, public readonly priority: u64) {}
}

export type Strategy = (hero: Hero) => Proposal | undefined;

export class Policy {
    constructor(public readonly choose: Strategy, public readonly order: u64) {}
}

// Every active policy is called once. Ties use player order, then formation order.
// Choose without committing so the caller may still override the winner.
export class Team {
    constructor(public readonly slots: (Policy | undefined)[]) {}

    select(): Proposal | undefined {
        let winner: Proposal | undefined = undefined;
        let order: u64 = 0;
        const n = number(count(0)!);
        for (let i = 0; i < n && i < this.slots.length; ++i) {
            const policy = this.slots[i];
            if (policy === undefined) continue;
            const me = new Hero(u64(i));
            if (!me.alive()) continue;
            const p = policy.choose(me);
            if (p === undefined || p.action.actor !== me.id || !p.action.canCast()) continue;
            if (winner === undefined || p.priority > winner.priority ||
                (p.priority === winner.priority && policy.order < order)) {
                winner = p;
                order = policy.order;
            }
        }
        return winner;
    }
}
