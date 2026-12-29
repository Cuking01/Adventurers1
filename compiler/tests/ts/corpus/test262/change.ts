// Copyright (C) 2021 Igalia, S.L. All rights reserved.
// Copyright (C) 2025 André Bargull. All rights reserved.
// Adapted from Test262. See LICENSE and README.md in this directory.

function equal(a: number[], b: readonly number[]) {
    if (a.length !== b.length) return false;
    for (let i = 0; i < b.length; ++i) if (a[i] !== b[i]) return false;
    return true;
}

function reverseAndReplace() {
    const a: readonly number[] = [0, 1, 2];
    const empty: number[] = [];
    const one = [0];
    if (empty.toReversed() === empty || empty.toReversed().length !== 0) return -1;
    if (one.toReversed() === one || one.toReversed()[0] !== 0) return -2;
    const reversed = a.toReversed();
    if (reversed === a || !equal(reversed, [2, 1, 0])) return -3;
    reversed[0] = 10;
    if (a.with(1, 1) === a || a.with(1, 3) === a) return -4;
    if (!equal(a.with(-3, 4), [4, 1, 2]) || !equal(a.with(-1, 4), [0, 1, 4])) return -5;
    if (a.with(-0, 4)[0] !== 4 || one.with(-0.5, 123)[0] !== 123) return -6;
    if (a[0] !== 0 || a[1] !== 1 || a[2] !== 2) return -7;

    return 42;
}

function spliced() {
    const b = [2, 0, 1];
    if (b.toSpliced(0, 0, -1) === b || b.toSpliced(0, 1, -1) === b) return -8;
    const copy = b.toSpliced(1, 0);
    if (copy === b || !equal(copy, b) || !equal(b, [2, 0, 1])) return -9;
    const words = ["first", "second", "third"];
    const prefix = words.toSpliced(1);
    if (prefix.length !== 1 || prefix[0] !== "first") return -10;
    const all = words.toSpliced(1, undefined);
    if (all.length !== 3 || all[0] !== "first" || all[1] !== "second" || all[2] !== "third") return -17;
    const c = [0, 1, 2, 3, 4];
    if (!equal(c.toSpliced(-3, 2), [0, 1, 4])) return -11;
    if (!equal(c.toSpliced(-20, 2), [2, 3, 4])) return -12;
    if (!equal(c.toSpliced(-Infinity, 2), [2, 3, 4])) return -13;
    if (!equal(c.toSpliced(10, 1, 5, 6), [0, 1, 2, 3, 4, 5, 6])) return -14;
    return 42;
}

function clamped() {
    const d = [0, 1, 2, 3, 4, 5];
    if (!equal(d.toSpliced(2, -1), d) || !equal(d.toSpliced(-4, -1), d)) return -15;
    if (!equal(d.toSpliced(2, 6), [0, 1]) || !equal(d.toSpliced(-4, 6), [0, 1])) return -16;
    return 42;
}

export function decide() {
    const first = reverseAndReplace();
    if (first !== 42) return first;
    const second = spliced();
    if (second !== 42) return second;
    return clamped();
}
