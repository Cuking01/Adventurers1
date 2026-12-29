interface Unit { hp: number; id: number; }
class Ally {
    constructor(public hp: number, public id: number) {}
}

function insert(items: Ally[]): Unit {
    items.push(new Ally(30, 3));
    gc.collect();
    return {id: 4, hp: 40};
}

export function decide() {
    const allies = [new Ally(10, 1), new Ally(20, 2)];
    const view: readonly Unit[] = allies;
    const reversed = view.toReversed();
    const changed = view.with(-1, insert(allies));
    const more = view.toSpliced(-2, 1, ...reversed, {id: 5, hp: 50});
    gc.collect();
    if (changed.length !== 3 || changed[2].hp !== 40 || changed[1] !== allies[1]) return -1;
    if (allies[2].id !== 3 || more.length !== 5 || more[4] !== allies[2]) return -2;
    if (more[0] !== more[2] || more[1] !== allies[1] || more[3].hp !== 50) return -3;
    more[0].hp += 7;
    reversed[0] = changed[2];
    if (allies[0].hp !== 17 || changed[0].hp !== 17 || allies[1].hp !== 20) return -4;
    const optional: readonly (Unit | undefined)[] = view;
    const copy = optional.with(0, undefined).toSpliced(2, 0, changed[2]).toReversed();
    if (copy[0] !== allies[2] || copy[1] !== reversed[0] || copy[3] !== undefined) return -5;
    const ids = [1, 2, 3];
    const both = ids.toSpliced(1, 1, ...ids);
    if (both.length !== 5 || both[3] !== 3 || ids.length !== 3) return -6;
    return more[0].hp + allies[1].hp + more[3].id;
}
