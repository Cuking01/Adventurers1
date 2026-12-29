type Target = { hp:number; mp?:number };
type Choice = Target | null | undefined;
function rating(x: Choice) {
    if (x == null) return -1;
    return x.hp + (x.mp ?? 3);
}

function choose(values: Target[]): Target | null {
    return values.find(t=>t.hp > 9) ?? null;
}

export function decide() {
    const values: Target[] = [{hp:3}, {mp:0, hp:10}];
    const hit = choose(values);
    const score = rating(hit);
    const popped = values.pop();
    const miss = choose(values);
    return score + rating(miss) + (hit?.hp ?? 0) + (popped?.hp ?? 0) + rating(values.pop());
}
