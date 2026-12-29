export interface Damageable {
    hp: number;
}

export interface Hero extends Damageable {
    id: number;
}

export function hurt(target: Damageable, n: number): void {
    target.hp -= n;
}

export function view(target: Hero): Damageable {
    return target;
}
