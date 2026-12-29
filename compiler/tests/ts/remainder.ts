export function decide() {
    const tiny = Number.MIN_VALUE;
    const huge = Number.MAX_VALUE;
    if (!Object.is(-0 % 1, -0) || !Object.is(-10 % 5, -0)) return -1;
    if (!Object.is(-tiny % -tiny, -0) || !Object.is(tiny % tiny, 0)) return -2;
    if (huge % (3 * tiny) !== 2 * tiny) return -3;
    if (-huge % -3 !== -2 || 18446744073709551616 % 3 !== 1) return -4;
    if (1 % -Infinity !== 1 || 6.5 % 4 !== 2.5 || -5.5 % 1.25 !== -0.5) return -5;
    if (!Number.isNaN(Infinity % 2) || !Number.isNaN(1 % -0)) return -6;
    if (!Number.isNaN(1 % NaN) || !Number.isNaN(NaN % -Infinity)) return -7;
    return 42;
}
