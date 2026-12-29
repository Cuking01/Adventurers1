// Copyright (C) 2016 the V8 project authors. All rights reserved.
// Copyright (C) 2020 Rick Waldron. All rights reserved.
// Adapted from Test262. See LICENSE and README.md in this directory.

function positions() {
    // Dense storage uses an explicit undefined element in place of a hole.
    const a: (number | undefined)[] = [1, 2, 3, 4, undefined, 5];
    if (a.at(0) !== 1 || a.at(3) !== 4 || a.at(4) !== undefined) return false;
    if (a.at(-1) !== 5 || a.at(-2) !== undefined || a.at(-3) !== 4) return false;
    const empty: number[] = [];
    return empty.at(-2) === undefined && empty.at(1) === undefined && !empty.includes(0);
}

function membership() {
    const a = [42, 0, 1, NaN];
    if (!a.includes(-0) || !a.includes(NaN) || a.includes(43)) return false;
    if (!a.includes(42, -0) || a.includes(1, Infinity)) return false;
    if (!a.includes(42, -Infinity) || a.includes(0, a.length)) return false;
    if (a.includes(NaN, a.length+1)) return false;
    const letters = ['a', 'b', 'c'];
    if (!letters.includes('a', 0) || letters.includes('a', 1)) return false;
    if (!letters.includes('b', -2) || letters.includes('b', -1)) return false;
    const object = {id:1};
    const objects = [object];
    return objects.includes(object) && !objects.includes({id:1});
}

export function decide() {
    if (!positions()) return -1;
    if (!membership()) return -2;
    return 42;
}
