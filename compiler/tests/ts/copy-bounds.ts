// Copyright (C) 2021 Igalia, S.L. All rights reserved.
// Test262 Array.prototype.with range failures. See corpus/test262/README.md.
export function decide(index: number) {
    const invalid = [3, 10, 9007199254740994, Infinity, -4, -10, -9007199254740994, -Infinity];
    return [0, 1, 2].with(invalid[index], 7)[0];
}
