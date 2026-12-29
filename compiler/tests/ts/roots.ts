// The only code that keeps tick's data alive between calls is its environment.
interface Item { payload: number[] }
type MaybeItem = number | Item;

function ticker(data: Item) {
    return () => {
        gc.collect();
        return ++data.payload[0];
    };
}

const tick = ticker({payload: [0]});

function build(depth: number, here: Item): Item {
    if (depth === 0) {
        gc.collect();
        return here;
    }
    const next = build(depth - 1, {payload: [depth]});
    gc.collect();
    return {payload: [here.payload[0] + next.payload[0]]};
}

function churn() {
    for (let i=0; i<40; i++) {
        const scratch = new Array<number>(96);
        scratch[0] = i;
    }
    return 2;
}

function choose(first: MaybeItem, tag: number, second: MaybeItem): Item {
    gc.collect();
    if (typeof first === 'number' || typeof second === 'number') return {payload: [-1]};
    return {payload: [first.payload[0] + second.payload[0] + tag]};
}

export function decide() {
    // Keep a temporary pair alive over a second argument's implicit collection.
    const pick = choose(build(4, {payload: [10]}), churn(), {payload: [12]});
    const xs: Item[] = [pick, {payload: [7]}];
    const kept = xs.filter((x, i) => {
        xs[i] = {payload: [100]};
        gc.collect();
        return x.payload[0] < 100;
    });
    const total = kept.reduce((a, v) => {
        gc.collect();
        return {payload: [a.payload[0] + v.payload[0]]};
    }, {payload: [0]} as Item);
    gc.collect();
    return total.payload[0] + tick();
}
