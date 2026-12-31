interface Ready { readonly kind: "ready"; value: number }
interface Wait { readonly kind: "wait"; until: number }
type Step = Ready | Wait;

interface Filter {
    ready(value: Step, i: number, values: readonly Step[]): value is Ready;
}
class Test implements Filter {
    ready(value: Step, index: number, steps: readonly Step[]): value is Ready {
        const ok = value.kind === "ready";
        return ok;
    }
}

const strategy: Filter = new Test();

function part(filter: Filter, value: Step, rows: readonly Step[]) {
    if (filter.ready(value, 0, rows)) return value.value;
    return value.until;
}

function at<T>(i: number, item: T | undefined, n: number): item is T {
    return item !== undefined;
}

interface ValueGuard<T> {
    present(i: number, item: T | undefined): item is T;
}

class Guard<T> implements ValueGuard<T> {
    present(marker: number, value: T | undefined): value is T {
        return at<T>(marker, value, 0);
    }
}

type Mode = "attack" | "heal" | "wait";
function usesMana(mode: Mode, i: number): mode is "attack" | "heal" {
    return mode === "attack" || mode === "heal";
}

function score(filter: Filter, rows: readonly Step[]) {
    const accept = (x: Step, i: number, xs: readonly Step[]) => filter.ready(x, i, xs);
    const alive: Ready[] = rows.filter(accept);
    const first = rows.find<Ready>(accept);
    const last = rows.findLast((x, i) => filter.ready(x, i, rows));
    gc.collect();
    if (!first || !last || alive.length !== 2 || first !== alive[0] || last !== alive[1]) return -1;
    return first.value + last.value + part(filter, rows[1], rows);
}

function amount(x: number | undefined) {
    const usable = (i: number, value: number | undefined) => value !== undefined;
    const alias = usable;
    if (!alias(0, x)) return 0;
    return x + 1;
}

function present(x: number | null | undefined): x is number {
    return x != null;
}

function optionalScore(x: number | undefined) {
    if (present(x)) return x + 1;
    const absent: undefined = x;
    return absent === undefined ? 0 : -1;
}

export function decide() {
    const modes: readonly Mode[] = ["attack", "wait", "heal", "attack"];
    const active: ("attack" | "heal")[] = modes.filter(usesMana);
    const attacks: "attack"[] = modes.filter((v, index) => v === "attack");
    if (active.length !== 3 || attacks.length !== 2) return -2;
    const optional: readonly (number | undefined)[] = [undefined, 0, 12, undefined];
    const valid: number[] = optional.filter(present);
    if (valid.length !== 2 || optionalScore(valid[0]) !== 1 || optionalScore(undefined) !== 0) return -4;
    const rule: ValueGuard<number> = new Guard<number>();
    const actual: number[] = optional.filter((x, i) => rule.present(i, x));
    gc.collect();
    if (actual.length !== 2 || actual[0] !== 0 || amount(undefined) !== 0) return -3;
    const rows: Step[] = [
        { kind: "ready", value: 2 }, { kind: "wait", until: 7 }, { kind: "ready", value: 20 }
    ];
    return score(strategy, rows) + amount(actual[1]);
}
