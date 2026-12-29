function check(start?: number, end?: number) {
    const a = [1, 2, 1];
    const prefix = a.toSpliced(1, end);
    const removed = a.splice(1, end);
    if (end === undefined) {
        if (prefix.length !== 3 || removed.length !== 0 || a.length !== 3) return false;
        if (a.lastIndexOf(1) !== 2 || a.lastIndexOf(1, end) !== 0) return false;
        if (a.indexOf(2, end) !== 1 || !a.includes(1, end)) return false;
        const empty: number[] = [];
        if (empty.lastIndexOf(1, end) !== -1) return false;
        const b = a.slice(start, end);
        if (b.length !== 3) return false;
        b.fill(3, start, end);
        if (b[0] !== 3 || b[2] !== 3) return false;
        a.copyWithin(1, 0, end);
        return a[1] === 1 && a[2] === 2;
    }
    return a.length === 2 && prefix.length === 2 && removed[0] === 2;
}

export function decide() {
    if (!check() || !check(0, 1)) return -1;
    const a = [1, 2, 3];
    const all = a.slice(undefined, undefined);
    if (all[2] !== 3 || a.lastIndexOf(2, undefined) !== -1) return -2;
    if (a.toSpliced(1, undefined).length !== 3 || a.toSpliced(1).length !== 1) return -3;
    return 42;
}
