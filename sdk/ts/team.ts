import { Hero } from "./hero";
import { count } from "./battle";

export class ProposalRank {
    constructor(public readonly priority: u64, public readonly score: number = 0) {}
}

export { ProposalRank as Proposal }; // Compatibility with earlier scripts.

export type Strategy = (hero: Hero) => ProposalRank | undefined;

export class Policy {
    constructor(public readonly choose: Strategy, public readonly order: u64) {}
}

// Every active policy is called once. Break ties by order, score, then slot.
// Choose without committing so the caller may still override the winner.
export class Team {
    constructor(public readonly slots: (Policy | undefined)[]) {}

    select(): Hero | undefined {
        let winner: Hero | undefined = undefined;
        let priority: u64 = 0;
        let score = 0;
        let order: u64 = 0;
        const n = number(count(0)!);
        for (let i = 0; i < n && i < this.slots.length; ++i) {
            const policy = this.slots[i];
            if (policy === undefined) continue;
            const me = new Hero(u64(i));
            if (!me.alive()) continue;
            const p = policy.choose(me);
            if (p === undefined || !me.hasProposal()) continue;
            const value = Number.isFinite(p.score) ? p.score : 0;
            if (winner === undefined || p.priority > priority ||
                (p.priority === priority && (policy.order < order ||
                 (policy.order === order && value > score)))) {
                winner = me;
                priority = p.priority;
                score = value;
                order = policy.order;
            }
        }
        return winner;
    }
}
