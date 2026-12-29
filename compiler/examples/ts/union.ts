type Effect =
    { kind: "hit"; power: number } |
    { kind: "heal"; amount: number } |
    { kind: "state"; tag: string };

function evaluate(effect: Effect) {
    if (effect.kind === "hit") return -effect.power;
    if (effect.kind === "heal") return effect.amount;
    return effect.tag.length;
}

function weight(value: string | number | null): number {
    if (typeof value === "string") return value.length;
    if (value === null) return 0;
    return value*2;
}

export function decide() {
    const effects: Effect[] = [
        { kind: "hit", power: 12 },
        { amount: 8, kind: "heal" },
        { kind: "state", tag: "冰寒" }
    ];
    const weights: (number | string | null)[] = [1, "abc", null, 3];
    return effects.map(evaluate).reduce((n,x)=>n+x,0)
        + weights.reduce((n:number,x)=>n+weight(x),0);
}
