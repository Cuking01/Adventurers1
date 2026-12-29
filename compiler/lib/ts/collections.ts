// Built-in advtsc collections. A linear, insertion-ordered table keeps memory
// use predictable on small VM heaps. Tombstones allow callbacks to erase or
// append entries while iterating. No cell points into an array's backing store.
class Entry<K, V> {
    constructor(public readonly key: K, public value: V) {}
}

export class Map<K, V> {
    private rows: (Entry<K, V> | undefined)[] = [];
    private count = 0;
    private iterating = 0;

    constructor(entries?: readonly [K, V][]) {
        if (entries) {
            for (const row of entries) this.set(row[0], row[1]);
        }
    }

    get size(): number { return this.count; }

    private position(key: K): number {
        for (let i = 0; i < this.rows.length; ++i) {
            const row = this.rows[i];
            if (row) {
                const k = row.key;
                // SameValueZero includes NaN and either sign of zero.
                if (k === key || (k !== k && key !== key)) return i;
            }
        }
        return -1;
    }

    private compact(): void {
        if (this.iterating || this.rows.length <= this.count * 2 + 8) return;
        const fresh: (Entry<K, V> | undefined)[] = [];
        for (const row of this.rows) if (row) fresh.push(row);
        this.rows = fresh;
    }

    set(key: K, value: V): Map<K, V> {
        const i = this.position(key);
        if (i < 0) {
            // Private intrinsic: only the stored key normalizes -0 to +0.
            // The caller's own key (possibly a shared union value) is unchanged.
            this.rows.push(new Entry<K, V>(__tsCanonicalKey(key), value));
            ++this.count;
        } else this.rows[i]!.value = value;
        return this;
    }

    has(key: K): boolean { return this.position(key) >= 0; }

    get(key: K): V | undefined {
        const i = this.position(key);
        return i < 0 ? undefined : this.rows[i]!.value;
    }

    delete(key: K): boolean {
        const i = this.position(key);
        if (i < 0) return false;
        this.rows[i] = undefined;
        --this.count;
        this.compact();
        return true;
    }

    clear(): void {
        if (this.iterating) {
            for (let i = 0; i < this.rows.length; ++i) this.rows[i] = undefined;
        } else this.rows = [];
        this.count = 0;
    }

    forEach(action: (value: V, key: K, map: Map<K, V>) => void): void {
        ++this.iterating;
        for (const row of this.rows) if (row) action(row.value, row.key, this);
        --this.iterating;
        this.compact();
    }

    keys(): K[] {
        const result: K[] = [];
        for (const row of this.rows) if (row) result.push(row.key);
        return result;
    }

    values(): V[] {
        const result: V[] = [];
        for (const row of this.rows) if (row) result.push(row.value);
        return result;
    }

    entries(): [K, V][] {
        const result: [K, V][] = [];
        for (const row of this.rows) if (row) result.push([row.key, row.value]);
        return result;
    }
}

export class Set<T> {
    private data: Map<T, boolean> = new Map<T, boolean>();

    constructor(items?: readonly T[]) {
        if (items) for (const item of items) this.add(item);
    }

    get size(): number { return this.data.size; }
    add(value: T): Set<T> { this.data.set(value, true); return this; }
    has(value: T): boolean { return this.data.has(value); }
    delete(value: T): boolean { return this.data.delete(value); }
    clear(): void { this.data.clear(); }
    keys(): T[] { return this.data.keys(); }
    values(): T[] { return this.data.keys(); }

    forEach(action: (value: T, key: T, set: Set<T>) => void): void {
        this.data.forEach((ignored, key) => action(key, key, this));
    }

    entries(): [T, T][] {
        const result: [T, T][] = [];
        for (const key of this.data.keys()) result.push([key, key]);
        return result;
    }
}

// Only the compiler calls these module-local helpers. Keep the array
// handle stable, including across clear(), until the last loop exits.
function __tsOpenMap<K,V>(items: Map<K,V>): (Entry<K,V> | undefined)[] {
    ++items.iterating;
    return items.rows;
}

function __tsCloseMap<K,V>(items: Map<K,V>): void {
    --items.iterating;
    items.compact();
}

function __tsOpenSet<T>(items: Set<T>): (Entry<T,boolean> | undefined)[] {
    return __tsOpenMap<T,boolean>(items.data);
}

function __tsCloseSet<T>(items: Set<T>): void {
    __tsCloseMap<T,boolean>(items.data);
}

// Stable bottom-up merge sort over a private snapshot. A comparator can
// mutate the source or allocate; neither affects the pending merge runs.
function __tsCompareText(a: string, b: string): number {
    return a < b ? -1 : a > b ? 1 : 0;
}

function __tsSorted<T>(items: readonly T[], compare: (a:T, b:T) => number): T[] {
    let active = items.slice();
    const n = active.length;
    if (n < 2) return active;
    let scratch = active.slice();
    for (let width = 1; width < n; width *= 2) {
        for (let first = 0; first < n; first += 2*width) {
            const middle = Math.min(first + width, n);
            const end = Math.min(middle + width, n);
            let left = first;
            let right = middle;
            for (let k = first; k < end; ++k) {
                let takeLeft = right >= end;
                if (!takeLeft && left < middle) {
                    const a = active[left];
                    const b = active[right];
                    // Undefined sorts last without calling user code.
                    // A NaN comparison result counts as a tie.
                    takeLeft = b === undefined || (a !== undefined && !(compare(a,b) > 0));
                }
                if (takeLeft) scratch[k] = active[left++];
                else scratch[k] = active[right++];
            }
        }
        const tmp = active;
        active = scratch;
        scratch = tmp;
    }
    return active;
}

function __tsSort<T>(items: T[], compare: (a:T, b:T) => number): T[] {
    const sorted = __tsSorted<T>(items, compare);
    for (let i = 0; i < sorted.length; ++i) {
        if (i < items.length) items[i] = sorted[i];
        else items.push(sorted[i]);
    }
    return items;
}
