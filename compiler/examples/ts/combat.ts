import { Damageable, hurt, view } from "./roles";

const hero = { id: 7, hp: 100, mp: 20 };
const gate = { hp: 50, armor: 4 };
const targets: Damageable[] = [hero, gate];

export function decide() {
    hurt(view(hero), 5);
    for (let i = 0; i < targets.length; i++) hurt(targets[i], 2);
    const target: Damageable = hero;
    if (target !== targets[0]) return -1;
    return hero.hp + gate.hp;
}
