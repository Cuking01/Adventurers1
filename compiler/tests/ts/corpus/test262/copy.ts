// Copyright (C) 2015 the V8 project authors. All rights reserved.
// Adapted from Test262. See LICENSE and README.md in this directory.

// The result code packs four single-digit elements in decimal order.
function check(target:number, start:number, end:number, expected:number) {
    const a = [0, 1, 2, 3];
    if (a.copyWithin(target, start, end) !== a) return false;
    return 1000*a[0] + 100*a[1] + 10*a[2] + a[3] === expected;
}

export function decide() {
    if (!check(0, 1, -1, 1223)) return -1;
    if (!check(0, -2, -1, 2123)) return -2;
    if (!check(-3, -2, -1, 223)) return -3;
    if (!check(0, -1, Infinity, 3123)) return -4;
    if (!check(-1, -2, Infinity, 122)) return -5;
    if (!check(-1, 0, Infinity, 120)) return -6;
    if (!check(-1, 2, Infinity, 122)) return -7;
    if (!check(0, -10, Infinity, 123)) return -8;
    if (!check(-9, -10, Infinity, 123)) return -9;
    if (!check(0, 1, -10, 123)) return -10;
    if (!check(0, -2, -10, 123)) return -11;
    if (!check(0, -9, -10, 123)) return -12;
    if (!check(-3, -2, -10, 123)) return -13;
    if (!check(-7, -8, -9, 123)) return -14;
    if (!check(-10, 0, Infinity, 123)) return -15;
    if (!check(0, 1, 6, 1233)) return -16;
    if (!check(0, 1, Infinity, 1233)) return -17;
    if (!check(0, 0, 0, 123)) return -18;
    if (!check(0, 0, 2, 123)) return -19;
    if (!check(0, 1, 2, 1123)) return -20;
    if (!check(1, 0, 2, 13)) return -21;
    const letters = ['a', 'b', 'c', 'd', 'e', 'f'];
    letters.copyWithin(3, 0);
    if (letters[3] !== 'a' || letters[4] !== 'b' || letters[5] !== 'c') return -22;
    const empty: number[] = [];
    if (empty.copyWithin(0,0) !== empty) return -23;
    return 42;
}
