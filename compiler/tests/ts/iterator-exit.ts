// A leaked active iterator would force clear() to retain an ever growing
// list of holes. Run well past the capacity of the small test heap.
function leave(table: Map<number,number>, n: number) {
    for (const [k,v] of table) {
        switch (n) {
        case 0: return v;
        case 1: break;
        default:
            for (const [key,value] of table) if (key === k) return value;
        }
        break;
    }
    return 1;
}

export function decide() {
    const rows = new Map<number,number>();
    let total = 0;
    for (let i=0; i<200; ++i) {
        rows.clear();
        rows.set(i,1);
        total += leave(rows,i%3);
        exit: {
            for (const r of rows) {
                if (r[0] === i) break exit;
            }
        }
        outer: for (const r of rows) {
            for (const t of rows) if (t[0] === r[0]) continue outer;
        }
    }
    return total === 200 ? 42 : -1;
}
