// A live iterator retains the collection handle, even if a callback
// replaces the original variable. Removed rows must not hide nullish keys.
interface Item { n: number; }
class Score { constructor(public n: number) {} }

function first(items: Map<number,Item>): Item {
    for (const [key,value] of items) {
        items.clear();
        return new Score(key + value.n);
    }
    return new Score(-1);
}

function double(n: number) { return 2 * n; }

function mapped() {
    let items = new Map<string,number>([["a",1],["b",2],["c",3]]);
    const source = items;
    const result = Array.from(items, ([key,n], i) => {
        if (i === 0) {
            items = new Map<string,number>();
            source.delete("b");
            source.set("c",7).set("d",9);
        }
        if (key === "c") {
            source.clear();
            source.set("e",3);
        }
        gc.collect();
        return n + i;
    });
    if (result.length !== 3 || result[0] !== 1 || result[1] !== 8 || result[2] !== 5) return false;
    const numbers = new Set([1,2,3]);
    const values = Array.from<number,number>(numbers, n => {
        if (n === 1) {
            numbers.delete(2);
            numbers.add(1).add(4);
        }
        return n;
    });
    if (values.length !== 3 || values[1] !== 3 || values[2] !== 4) return false;
    return Array.from(numbers,double)[2] === 8 && Array.from(numbers,()=>5)[0] === 5;
}

function nested() {
    const rows = new Set<number | undefined>([undefined,1,2]);
    let visits = 0;
    const read: (()=>number)[] = [];
    outer: for (const key of rows) {
        read.push(() => key ?? 7);
        for (const inner of rows) {
            ++visits;
            if (key === undefined) {
                rows.delete(1);
                rows.add(3);
                continue outer;
            }
            if (key === 2) break;
            if (inner === 2) break outer;
        }
    }
    gc.collect();
    return visits === 4 && read.length === 3 && read[0]() === 7 && read[1]() === 2 && read[2]() === 3;
}

function pairs() {
    const m = new Map<number | undefined,number>();
    m.set(undefined,7);
    // The value must be copied before the key's default mutates its row.
    for (const [key = m.set(undefined,19).size + 34, n] of m) {
        if (key + n !== 42) return false;
    }
    for (const pair of m) {
        pair[1] = 42;
        if (m.get(undefined) !== 19) return false;
    }
    let sum = 0;
    for (const [,n] of m) {
        sum += n;
        if (n === 19) m.set(1,23);
    }
    return sum === 42;
}

export function decide() {
    if (!mapped()) return -1;
    if (!nested()) return -2;
    if (!pairs()) return -3;
    const items = new Map<number,Item>();
    for (let i=0; i<14; ++i) items.set(2+i, new Score(i+40));
    const saved = first(items);
    gc.collect();
    return saved.n + items.size;
}
