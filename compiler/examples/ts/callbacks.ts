function counter(initial: number): (x: number) => number {
    return n => initial += n;
}

function double(x: number) { return x*2; }

const count = counter(0);

export function decide() {
    const values = [1, 2, 3];
    const add: (() => number)[] = [];
    for (let i = 0; i < 3; ++i) add.push(() => i);
    let bonus = 0;
    values.forEach((v, i) => { bonus += v + i; });
    const scores = values.map(double).map((x, i) => x + add[i]());
    if (!scores.some(x => x > 4) || !scores.every(x => x > 0)) return -1;
    const hits = scores.filter(x => x > 2);
    return count(hits.reduce((acc, n) => acc + n, bonus));
}
