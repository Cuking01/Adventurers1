import { count } from "../../sdk/ts/battle";
import { Hero } from "../../sdk/ts/hero";
import { Skill } from "../../sdk/ts/skill";
import { ProposalRank } from "../../sdk/ts/team";
import { enemy, none, Success } from "../../sdk/ts/query";

// Returning a rank for a wait keeps the SDK's hasProposal check, just as
// in C++. The host has no action stored in that case.
export const wait = new ProposalRank(0);
const hp: number[] = [0, 0, 0, 0, 0];
let slots = 0;
let start: u64 = enemy;
let hits = 0;
let cycle = 0;

export function scout(): void {
    // Periodically collect between decisions, including in debug builds.
    if (++cycle === 8) {
        gc.collect();
        cycle = 0;
    }
    slots = number(count(1)!);
    for (let i = 0; i < slots; ++i) {
        const target = new Hero(enemy + u64(i));
        hp[i] = target.alive() ? target.hp()! : 0;
    }

    start = enemy;
    hits = 0;
    let bestTotal = 0;
    for (let i = 0; i < slots; ++i) {
        let live = 0;
        let total = 0;
        for (let j = i; j < i + 3 && j < slots; ++j) {
            if (hp[j] > 0) {
                ++live;
                total += hp[j];
            }
        }
        if (live > hits || (live === hits && total < bestTotal)) {
            start = enemy + u64(i);
            hits = live;
            bestTotal = total;
        }
    }
}

export function areaStart(): u64 { return start; }
export function areaHits(): number { return hits; }

export function strike(skill: Skill, preferred: u64 = none): boolean {
    let best = none;
    let low = 0;
    for (let i = 0; i < slots; ++i) {
        const target = enemy + u64(i);
        if (hp[i] <= 0) continue;
        if (target !== preferred && best !== none && hp[i] >= low) continue;
        if (!skill.canTarget(target)) continue;
        best = target;
        low = hp[i];
        if (best === preferred) break;
    }
    return best !== none && skill.propose(best) === Success;
}
