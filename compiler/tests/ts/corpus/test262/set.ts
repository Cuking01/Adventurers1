// Copyright (C) 2015 the V8 project authors. All rights reserved.
// Adapted from Test262. See LICENSE and README.md in this directory.

export function decide() {
    const zeros = new Set([-0]);
    if (zeros.add(-0).add(0) !== zeros || zeros.size !== 1) return -1;
    let reciprocal = 0;
    zeros.forEach(value => { reciprocal = 1 / value; });
    if (reciprocal !== Infinity) return -2;

    const added = new Set<number>();
    if (added.add(1).add(1) !== added || added.size !== 1) return -3;
    let emitted = 0;
    added.forEach((value, key, receiver) => {
        if (receiver !== added || value !== key) emitted = -100;
        if (key < 3) receiver.add(key + 1);
        emitted = emitted * 10 + key;
    });
    if (emitted !== 123) return -4;

    const replay = new Set([1,2,3]);
    let order = 0;
    replay.forEach((value, key, receiver) => {
        if (receiver !== replay || value !== key) order = -100;
        if (value === 2) replay.delete(1);
        if (value === 3) replay.add(1);
        order = order * 10 + key;
    });
    if (order !== 1231) return -5;
    return 42;
}
