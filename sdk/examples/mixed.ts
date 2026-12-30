import { tick, count, roster } from "../ts/battle";
import { enemy, none } from "../ts/query";
import { Hero } from "../ts/hero";
import { Skill, Action } from "../ts/skill";
import { Copper, CopperId } from "../ts/heroes/copper";
import { Ice, IceId } from "../ts/heroes/ice";
import { Sunshine, SunshineId } from "../ts/heroes/sunshine";

class Choice {
    priority: number = 0;
    best: Action | undefined = undefined;
    enemies: number = number(count(1)!);

    offer(action: Action, score: number): void {
        if (score > this.priority && action.canCast()) {
            this.priority = score;
            this.best = action;
        }
    }

    single(skill: Skill, score: number, prey: u64 = none): void {
        if (score <= this.priority) return;
        let chosen = none;
        let lowest = 0;
        for (let i = 0; i < this.enemies; ++i) {
            const target = enemy + u64(i);
            if (!skill.canCast(target)) continue;
            if (target === prey) { chosen = target; break; }
            const hp = new Hero(target).hp()!;
            if (chosen === none || hp < lowest) {
                chosen = target;
                lowest = hp;
            }
        }
        if (chosen !== none) this.offer(skill.action(chosen), score);
    }
}

function copper(c: Choice, guard: Copper): void {
    c.offer(guard.taunt().action(), 92);
    const tough = guard.fortitude()!.valid();
    if (guard.gale().rank() === 2 && tough) c.offer(guard.gale().action(enemy), 84);
    c.single(guard.charge(), 60);
    if (guard.charge().remaining()! > 0) {
        if (tough) c.offer(guard.gale().action(enemy), 58);
        c.single(guard.sword(), 25);
    }
}

function ice(c: Choice, mage: Ice): void {
    const ult = mage.ultimate();
    c.offer(ult.action(), 96);
    if (ult.remaining() === 0 && mage.mp()! >= ult.cost()!.mp) return;
    let live = 0;
    for (let j = 0; j < c.enemies && j < 3; ++j)
        if (new Hero(enemy + u64(j)).alive()) live++;
    if (live > 1) c.offer(mage.iceRain().action(enemy), 72);
    c.single(mage.frostBolt(), 66);
    c.single(mage.staff(), 22);
}

function sunshine(c: Choice, hunter: Sunshine): void {
    const buff = hunter.find(4, hunter.id)!; // Stealth
    const hidden = buff.valid();
    if (!hidden) c.offer(hunter.conceal().action(), 94);
    const prey = hunter.prey()!;
    if (prey === none) c.single(hunter.hunt(), 90);
    if (hidden && buff.info()!.expires > tick() + 8 &&
        hunter.potential()! < hunter.spendLimit()!) return;
    c.single(hunter.assassinate(), hidden ? 100 : 68, prey);
    c.single(hunter.dagger(), hidden ? 99 : 30, prey);
}

// Mirror simulator/mixed.cpp. Only the winner of arbitration commits.
export function decide(): void {
    // Keep large sweeps out of the single-decision budget in debug builds.
    if (tick() % 32 < 2) gc.collect();
    const c = new Choice();
    for (const id of roster(0)!) {
        const hero = new Hero(id);
        if (!hero.alive()) continue;
        const type = hero.type();
        if (type === CopperId) copper(c, new Copper(id));
        else if (type === IceId) ice(c, new Ice(id));
        else if (type === SunshineId) sunshine(c, new Sunshine(id));
    }
    c.best?.cast();
}
