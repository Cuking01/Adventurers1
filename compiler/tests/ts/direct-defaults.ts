function select(first: number = 8, second: number = 3, enabled: boolean = true) {
    return enabled ? first - second : second;
}

function captured(start: number = 40, step: number = start / 20) {
    return () => { start += step; return start; };
}

let checks = 0;
function probe(value: number | undefined) {
    ++checks;
    return value;
}
function dynamic(value: number = 7) { return value; }
function indirect(value: number = 5) { return value; }
function maybe(value: number | null = 13) { return value ?? 9; }

export function decide() {
    const f = captured();
    if (f() !== 42 || f() !== 44 || captured(20)() !== 21) return -1;
    if (select() !== 5 || select(0, undefined) !== -3 || select(undefined, 0, false) !== 0) return -2;
    const count = checks;
    if (dynamic(probe(0)) !== 0 || dynamic(probe(undefined)) !== 7 || checks !== count + 2) return -3;
    const alias = indirect;
    if (indirect() !== 5 || alias(undefined) !== 5 || alias(0) !== 0) return -4;
    if (maybe(null) !== 9 || maybe() !== 13) return -5;
    return select(45);
}
