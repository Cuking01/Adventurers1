// Re-enter the same script and exercise a new deterministic operation sequence each time.
let seed = 0;
let state = 0;

function draw(bound: number) {
    state = (state * 48271) % 2147483647;
    return state % bound;
}

function offset(): number {
    const index = draw(29);
    if (index === 0) return NaN;
    if (index === 1) return Infinity;
    if (index === 2) return -Infinity;
    if (index === 3) return -0;
    return index - 16 + 0.5;
}

function optional(): number | undefined {
    return draw(4) === 0 ? undefined : offset();
}

export function decide() {
    state = 1 + (++seed) * 1009;
    let a = [5, 1, 5, 3, 4];
    let hash = 0;
    for (let step = 0; step < 80; ++step) {
        const x = offset();
        const y = optional();
        const value = draw(10);
        let observed = 0;
        switch (draw(11)) {
            case 0: a = a.toReversed(); break;
            case 1: a = a.toSpliced(x, y); break;
            case 2: a = a.toSpliced(x); break;
            case 3: a = a.toSpliced(x, 1, ...a, value); break;
            case 4: {
                const idx = draw(a.length * 2) - a.length;
                const b = a.with(idx, value);
                observed = a.at(idx) ?? -1;
                a = b;
                break;
            }
            case 5: observed = a.indexOf(value, y) + a.lastIndexOf(value, y); break;
            case 6: a = a.slice(optional(), y); break;
            case 7: a.fill(value, y, optional()); break;
            case 8: observed = a.splice(x, y).length; break;
            case 9: a.copyWithin(x, offset(), y); break;
            default: a = a.toSpliced(x, offset(), value, 3);
        }
        if (a.length < 1) a = [value, 5, 2];
        if (a.length > 10) a = a.slice(1, 10);
        const sum = a.reduce((v, n, i) => v + (n + 1) * (i + 1), 0);
        hash = (hash * 137 + sum + observed + 3) % 1000000007;
    }
    return hash;
}
