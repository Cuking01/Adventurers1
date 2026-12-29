// Copyright (C) 2014 the V8 project authors. All rights reserved.
// Copyright (C) 2015 the V8 project authors. All rights reserved.
// Adapted from Test262. See LICENSE and README.md in this directory.

export function decide() {
    const map = new Map<number,number>([[1,11],[2,22]]);
    const set = new Set([1,2]);
    let keys = 0;
    let values = 0;
    for (const row of map) {
        if (row.length !== 2) return -1;
        keys = keys * 10 + row[0];
        values = values * 100 + row[1];
        if (row[0] === 1) map.set(3,33);
    }
    if (keys !== 123 || values !== 112233) return -2;
    let digits = 0;
    for (const key of set) {
        digits = digits * 10 + key;
        if (key === 1) set.add(3);
    }
    if (digits !== 123) return -3;

    map.clear();
    set.clear();
    map.set(0,11).set(1,22);
    set.add(0).add(1);
    let seen = 0;
    for (const [key,value] of map) {
        if (key !== seen || value !== 11 + 20 * seen) return -4;
        if (seen === 0) {
            map.delete(1);
            map.set(1,31);
        }
        ++seen;
    }
    if (seen !== 2) return -5;
    seen = 0;
    for (const key of set) {
        if (key !== seen) return -6;
        if (seen === 0) {
            set.delete(1);
            set.add(1);
        }
        ++seen;
    }
    if (seen !== 2) return -7;

    set.delete(1);
    map.delete(1);
    let count = 0;
    for (const key of set) {
        if (key !== 0) return -8;
        set.add(1);
        set.delete(1);
        ++count;
    }
    for (const [key,value] of map) {
        if (key !== 0 || value !== 11) return -9;
        map.set(1,22);
        map.delete(1);
        ++count;
    }
    return count === 2 ? 42 : -10;
}
