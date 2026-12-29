// Copyright (C) 2015 the V8 project authors. All rights reserved.
// Copyright (C) 2026 Christian Sagstetter. All rights reserved.
// Adapted from Test262. See LICENSE and README.md in this directory.

export function decide() {
    const added = new Map<string, number>([['a', 1]]);
    const chain = added.set('a', 11);
    if (chain !== added || chain.get('a') !== 11 || chain.size !== 1) return -1;
    if (chain.set('a', 1).set('b', 2) !== added) return -2;
    let order = '';
    let digits = 0;
    added.forEach((value, key, receiver) => {
        if (key === 'a') receiver.set('c', 3);
        order += key;
        digits = digits * 10 + value;
    });
    if (order !== 'abc' || digits !== 123) return -3;

    const revisited = new Map<string, number | string>([['a', 1], ['b', 2]]);
    let events = '';
    revisited.forEach((value, key) => {
        if (value === 1) {
            revisited.delete('a');
            revisited.set('a', 'last');
        }
        events += key;
    });
    if (events !== 'aba' || revisited.size !== 2 || revisited.get('a') !== 'last') return -4;

    const values = new Map<number, number>();
    const variants = [NaN, 0/0, Math.sqrt(-1), Infinity-Infinity];
    for (let i=0; i<variants.length; ++i) {
        const k = variants[i];
        if (values.has(k) !== (i>0)) return -5;
        if (values.get(k) !== (i>0 ? i-1 : undefined)) return -6;
        values.set(k,i);
        if (values.get(NaN) !== i || values.size !== 1) return -7;
    }
    return 42;
}
