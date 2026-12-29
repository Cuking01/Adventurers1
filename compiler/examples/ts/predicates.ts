type Score = number[] | number | string | null | undefined;

function score(input: Score): number {
    if (Array.isArray(input)) return input.reduce((a,b) => a+b,0);
    if (input == null || typeof input === "string") return 0;
    return Number.isSafeInteger(input) ? Math.sign(input) : 0;
}

function valid(input: Score) { return Number.isFinite(input); }

export function decide() {
    if (valid("4") || valid(null) || valid(undefined) || valid([3]) || !valid(3)) return -1;
    if (!Object.is(Math.sign(-0),-0) || Object.is(-0,0)) return -2;
    if (!Object.is(Number.NaN,NaN) || Number.isNaN("NaN")) return -3;
    if (Number.isSafeInteger(Number.MAX_SAFE_INTEGER+1)) return -4;
    return score([21,20]) + score(2) + score(undefined) + score(Number.POSITIVE_INFINITY);
}
