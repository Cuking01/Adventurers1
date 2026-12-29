interface Stat { readonly value: number }
function score(n: number): Stat { return {value: n}; }

function make(target: Stat) {
    let count = 0;
    return [2,3].map(score).map(stat => () => target.value + stat.value + ++count);
}

export function decide() {
    const callbacks = make({value: 36});
    const bonus = ((bonus: number) => () => bonus)(2);
    if (callbacks[1]() !== 40) return -1;
    return callbacks[0]() + bonus();
}
