export function decide() {
    const a = [1, 2, 3, 4];
    const removed = a.splice(1, 2, 7, 8, 9);
    if (removed[0] !== 2 || removed[1] !== 3 || a[4] !== 4) return -1;
    const tail = a.splice(-2, 1);
    if (tail[0] !== 9 || a[3] !== 4) return -2;

    a.copyWithin(1, 0, 3).reverse();
    const head = a.shift();
    if (head !== 8 || a.unshift(5, 6) !== 5) return -3;
    a.fill(9, -2, -1);
    const pair = a.slice(-3, -1);
    if (pair[0] !== 7 || pair[1] !== 9 || a.at(-1) !== 1) return -4;
    if (!a.includes(7, -3) || a.indexOf(9) !== 3 || a.lastIndexOf(1, -1) !== 4) return -5;
    return a.reduce((sum, x) => sum + x, 0) + head + removed[0] + removed[1] + 1;
}
