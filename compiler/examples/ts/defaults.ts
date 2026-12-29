let calls = 0;
function base(x: number = ++calls, y: number = x + 1) { return y; }
class Score { constructor(public value = 40) {} }
class Derived extends Score {}
function fallback<T>(value: T, copy: T = value) { return copy; }

export function decide() {
    const f: (n?: number) => number = (n = 40) => n + 2;
    const empty: number[] = [];
    const [x = 40] = empty;
    if (x !== 40 || new Derived().value !== 40 || fallback(40) !== 40) return -1;
    const alias = base;
    const count = calls;
    if (alias() !== count + 2 || alias(0) !== 1 || calls !== count + 1) return -2;
    return f(undefined);
}
