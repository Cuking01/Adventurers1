import { read } from "./query";

export function tick(): u64 { return read(0, 0)!; }
export function limit(): u64 { return read(1, 0)!; }
export function first(): u64 { return read(2, 0)!; }
export function count(side: u64): u64 | undefined { return read(3, side); }
export function random64(): u64 { return read(5, 0)!; }
export function seconds(): number { return number(tick()) / 40; }

export function roster(side: u64): u64[] | undefined {
    const data: u64[] = [side, 0, 0, 0, 0, 0];
    if (__builtin_sys(4, data) !== 0) return undefined;
    const ids: u64[] = [];
    for (let i = 0; i < number(data[0]); ++i) ids.push(data[1 + i]);
    return ids;
}
