// Math's 32-bit integer operations take numbers, even outside the
// conversion range of a signed or unsigned VM integer.
const word = 4294967296;
const high = word * 2147483648;
const edge = high * 2097152;
const samples = [
    -Infinity, -Number.MAX_VALUE, -edge, -high - 2048, -high, -Number.MAX_SAFE_INTEGER,
    -word - 0.75, -word + 0.5, -2147483648, -1.99, -Number.MIN_VALUE, -0, 0,
    Number.MIN_VALUE, 0.99, 1.875, 2, 2147483647, 2147483648, word - 1, word,
    word + 7.5, Number.MAX_SAFE_INTEGER, high, high + 2048, edge - 2147483648,
    edge, Number.MAX_VALUE, Infinity, NaN
];

let calls = 0;
function next(): number { return ++calls; }

export function decide() {
    calls = 0;
    if (Math.imul(next(), next() + 1) !== 3 || Math.clz32(next()) !== 30 || calls !== 3) return -1;
    if (!Object.is(Math.imul(-0, -1), 0) || Math.imul(word - 1, 7) !== -7) return -2;
    if (Math.clz32(NaN) !== 32 || Math.clz32(-1.5) !== 0 || Math.imul(high + 2048, 3) !== 6144) return -3;
    let digest = 0;
    for (const x of samples) {
        digest = (digest * 37 + Math.clz32(x)) % 1000000007;
        for (const y of samples) {
            digest = (digest * 97 + Math.imul(x, y) + word) % 1000000007;
        }
    }
    return digest;
}
