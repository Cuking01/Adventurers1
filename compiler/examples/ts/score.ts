export function score(hp: number, attack: number): number {
    return hp <= 0 ? 0 : attack + 100 / hp;
}
